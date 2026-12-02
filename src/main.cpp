#include <Arduino.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <cstring>
#include <vector>

#include "card_store.h"
#include "config.h"
#include "event_log.h"
#include "feedback.h"
#include "nfc_reader.h"
#include "range_sensor.h"
#include "state_machine.h"
#include "web_api.h"

#ifdef RANGE_SENSOR_HCSR04
#include "hcsr04.h"
Hcsr04 range_sensor;
#else
#include "lidar_uart.h"
LidarUart range_sensor;
#endif

namespace {

NfcReader nfc;
Feedback feedback;
StateMachine state_machine;
CardStore cards;
EventLog event_log;
WebApi web_api;

// Guards `cards`/`event_log` (LittleFS I/O), since web_api's routes now
// touch both from AsyncTCP's own task while loop() keeps touching them too.
SemaphoreHandle_t io_mutex = nullptr;

struct IoLock {
    IoLock() { xSemaphoreTake(io_mutex, portMAX_DELAY); }
    ~IoLock() { xSemaphoreGive(io_mutex); }
};

// Sensing + NFC polling (spec 09) lives on its own task at SAMPLE_HZ; it only
// ever pushes raw events, never touches the state machine, so there is one
// writer (this task) and one reader (loop(), on the other core) per queue.
struct SensorEvent {
    enum Kind { kTick, kRange, kFault, kCard } kind;
    RangeSample range;
    uint32_t now_ms = 0;
    char uid_hex[21] = {0};
};

QueueHandle_t sensor_queue = nullptr;
uint32_t g_dropped_events = 0;

void sensingTask(void*) {
    for (;;) {
        uint32_t now = millis();

        SensorEvent tick{};
        tick.kind = SensorEvent::kTick;
        tick.now_ms = now;
        if (xQueueSend(sensor_queue, &tick, 0) != pdTRUE) ++g_dropped_events;

        RangeSample sample;
        if (range_sensor.poll(sample)) {
            SensorEvent ev{};
            ev.kind = SensorEvent::kRange;
            ev.range = sample;
            ev.now_ms = now;
            if (xQueueSend(sensor_queue, &ev, 0) != pdTRUE) ++g_dropped_events;
        }

        if (range_sensor.takeFaultEvent()) {
            SensorEvent ev{};
            ev.kind = SensorEvent::kFault;
            ev.now_ms = now;
            if (xQueueSend(sensor_queue, &ev, 0) != pdTRUE) ++g_dropped_events;
        }

        Uid uid;
        if (nfc.poll(uid)) {
            // Known/label is decided in loop() (CardStore does LittleFS I/O,
            // and only loop() touches it, so there is one file-accessing
            // task, same rule as the sensor_queue single-writer/reader split).
            SensorEvent ev{};
            ev.kind = SensorEvent::kCard;
            ev.now_ms = now;
            uid.toHex(ev.uid_hex);
            if (xQueueSend(sensor_queue, &ev, 0) != pdTRUE) ++g_dropped_events;
        }

        vTaskDelay(pdMS_TO_TICKS(1000 / SAMPLE_HZ));
    }
}

const char* stateName(State s) {
    switch (s) {
        case State::Disarmed: return "DISARMED";
        case State::ExitDelay: return "EXIT_DELAY";
        case State::Armed: return "ARMED";
        case State::EntryDelay: return "ENTRY_DELAY";
        case State::Alarm: return "ALARM";
    }
    return "?";
}

const char* srcName(Src s) {
    switch (s) {
        case Src::Card: return "card";
        case Src::Web: return "web";
        case Src::Sensor: return "sensor";
        case Src::System: return "system";
    }
    return "?";
}

uint16_t g_baseline_cm = 0;
uint16_t g_trip_cm = 0;
bool g_entry_was_fault = false;
RangeSample g_last_sample = {0, 0, false, 0};
char g_ip[16] = "0.0.0.0";

// Learn mode (spec 07 `POST /api/cards/learn`): StateMachine::handleLearn
// only ever emits Effect::StartLearn when already DISARMED (T03-fix), so
// these are only ever set from loop()'s own web-command drain below, never
// raced against sensingTask.
bool g_learn_active = false;
uint32_t g_learn_until_ms = 0;
char g_learn_label[16] = {0};

// Appends to `event_log` under `io_mutex` and, if it succeeded, pushes the
// same entry to any SSE `log` subscribers. The single call site every
// `event_log.append()` in this file should go through instead.
uint32_t logAndPush(const char* type, const char* src, const char* detail) {
    uint32_t seq;
    {
        IoLock lock;
        seq = event_log.append(type, src, detail);
    }
    web_api.notifyLog(seq, millis(), type, src, detail);
    return seq;
}

// Turns StateMachine effects into the exact spec-16 serial lines, the
// EventLog entries spec 08 defines, and the feedback calls the steady-state
// Feedback::apply() can't drive by itself (one-shot chime, immediate buzzer
// cutoff).
void applyEffects(const std::vector<Effect>& effects, uint32_t now_ms) {
    // A fault-driven batch carries exactly one Effect::Log alongside the
    // SetState that explains it (tryFinishExitDelay's refusal or
    // handleFault's trip); scan once so the Log case below logs the right
    // type/src instead of guessing. (PROGRESS.md T03-fix finding 3: this
    // used to print two contradictory [LOG] lines per fault.)
    const char* fault_detail = "exit_delay_refused";
    const char* fault_src = "system";
    for (const Effect& e : effects) {
        if (e.kind == Effect::SetState && e.to_state == State::EntryDelay && e.fault) {
            fault_detail = "armed_fault";
            fault_src = "sensor";
        }
    }

    for (const Effect& e : effects) {
        switch (e.kind) {
            case Effect::SetState: {
                // Learn mode is DISARMED-only. Without this, starting learn and
                // then arming (from the web) left it running, and the next card
                // tap was enrolled instead of disarming the system.
                if (e.to_state != State::Disarmed) g_learn_active = false;
                Serial.printf("[STATE] %s->%s src=%s", stateName(e.from_state),
                              stateName(e.to_state), srcName(e.src));
                char detail[24] = "";
                if (e.to_state == State::Armed) {
                    Serial.printf(" baseline=%u", e.baseline_cm);
                    g_baseline_cm = e.baseline_cm;
                    snprintf(detail, sizeof(detail), "baseline=%u", e.baseline_cm);
                } else if (e.to_state == State::EntryDelay) {
                    if (e.fault) {
                        Serial.print(" fault=true");
                        g_entry_was_fault = true;
                        snprintf(detail, sizeof(detail), "fault=true");
                    } else {
                        Serial.printf(" d=%u", e.trip_d_cm);
                        g_trip_cm = e.trip_d_cm;
                        g_entry_was_fault = false;
                        snprintf(detail, sizeof(detail), "d=%u", e.trip_d_cm);
                    }
                }
                Serial.println();

                if (e.to_state == State::Armed && e.from_state == State::ExitDelay) {
                    feedback.armedChime(now_ms);
                }
                if (e.to_state == State::Disarmed && e.from_state == State::Alarm) {
                    feedback.silenceBuzzer();
                }

                const char* log_type = nullptr;
                switch (e.to_state) {
                    case State::ExitDelay: log_type = "arm_start"; break;
                    case State::Armed: log_type = "armed"; break;
                    case State::EntryDelay: log_type = "entry_delay"; break;
                    case State::Alarm: log_type = "alarm"; break;
                    case State::Disarmed: log_type = "disarmed"; break;
                }
                if (log_type) logAndPush(log_type, srcName(e.src), detail);
                break;
            }
            case Effect::Log:
                logAndPush("sensor_fault", fault_src, fault_detail);
                break;
            case Effect::Beep:
                if (e.silence) feedback.silenceBuzzer();
                break;
            case Effect::StartLearn:
                break;  // activated by the caller in loop()'s web-command drain, not here
        }
    }
}

void handleCardEvent(const SensorEvent& ev) {
    Uid uid;
    parseHexUid(ev.uid_hex, uid);  // ev.uid_hex came from Uid::toHex(), always valid

    if (g_learn_active) {
        g_learn_active = false;  // one scan per learn session, success or not
        bool ok;
        {
            IoLock lock;
            ok = cards.add(uid, g_learn_label);
        }
        Serial.printf("[NFC] uid=%s result=%s\r\n", ev.uid_hex, ok ? "ok" : "denied");
        if (ok) {
            logAndPush("card_added", "web", ev.uid_hex);
            feedback.cardAccepted(ev.now_ms, g_learn_label);
        } else {
            feedback.cardRejected(ev.now_ms);
        }
        return;
    }

    char label[16] = {0};
    bool known;
    {
        IoLock lock;
        known = cards.lookup(uid, label, sizeof(label));
    }

    if (known) {
        Serial.printf("[NFC] uid=%s result=ok\r\n", ev.uid_hex);
        logAndPush("card_ok", "card", ev.uid_hex);

        // Spec 14: with a faulty sensor, arming is refused up front (two low
        // beeps), not 25 s later when EXIT_DELAY runs out of samples.
        // Disarming is never blocked.
        if (state_machine.state() == State::Disarmed && !range_sensor.sensorOk()) {
            logAndPush("sensor_fault", "card", "arm_refused");
            feedback.cardRejected(ev.now_ms);
            return;
        }
        feedback.cardAccepted(ev.now_ms, label);

        Input in{};
        in.kind = (state_machine.state() == State::Disarmed) ? Input::Arm : Input::Disarm;
        in.src = Src::Card;
        in.now_ms = ev.now_ms;
        std::vector<Effect> effects;
        state_machine.handle(in, effects);
        applyEffects(effects, ev.now_ms);
    } else {
        Serial.printf("[NFC] uid=%s result=denied\r\n", ev.uid_hex);
        logAndPush("card_denied", "card", ev.uid_hex);
        feedback.cardRejected(ev.now_ms);
    }
}

// Debug serial commands, so the sim can exercise persistence and the log ring
// by hand. Compiled into every build but inert until unlocked with the PIN
// (`!debug <pin>`), for two reasons:
//  - wokwi.toml can only name one firmware path, so the old `-DDEBUG_CMDS`
//    second env had to be hand-edited in before every manual test and
//    silently booted the wrong binary when that was forgotten. One binary
//    removes that footgun (PROGRESS.md Blockers).
//  - `!addcard`/`!removecard`/`!clearlog` change the card allow-list and the
//    audit log, which spec 06 requires a PIN for. Serial access must not be a
//    PIN-free bypass of the web UI's auth (T05 review R3), so the unlock goes
//    through WebApi::tryPin() and shares its lockout counters.
// The PIN itself is never echoed back. See docs/manual-tests/T05-persist.md.
bool g_debug_cmds = false;

void handleDebugLine(const String& line) {
    if (line.startsWith("!debug ") && line != "!debug off") {
        String pin = line.substring(7);
        pin.trim();
        switch (web_api.tryPin(pin.c_str(), "system", "serial")) {
            case WebApi::PinResult::Ok:
                g_debug_cmds = true;
                Serial.println("[DEBUG] enabled");
                break;
            case WebApi::PinResult::LockedOut:
                Serial.println("[DEBUG] locked out");
                break;
            case WebApi::PinResult::BadPin:
                Serial.println("[DEBUG] bad pin");
                break;
        }
        return;
    }
    if (!g_debug_cmds) {
        Serial.println("[DEBUG] locked (send '!debug <pin>' first)");
        return;
    }
    if (line == "!debug off") {
        g_debug_cmds = false;
        Serial.println("[DEBUG] disabled");
    } else if (line == "!reboot") {
        Serial.println("[DEBUG] rebooting");
        delay(20);  // let the line above drain before the UART resets
        ESP.restart();
    } else if (line.startsWith("!addcard ")) {
        int sp = line.indexOf(' ', 9);
        String hex = sp < 0 ? line.substring(9) : line.substring(9, sp);
        String label = sp < 0 ? "" : line.substring(sp + 1);
        Uid uid;
        bool ok;
        {
            IoLock lock;
            ok = parseHexUid(hex.c_str(), uid) && cards.add(uid, label.c_str());
        }
        if (ok) logAndPush("card_added", "system", hex.c_str());
        Serial.printf("[DEBUG] addcard uid=%s ok=%d\r\n", hex.c_str(), ok);
    } else if (line.startsWith("!removecard ")) {
        String hex = line.substring(12);
        Uid uid;
        bool ok;
        {
            IoLock lock;
            ok = parseHexUid(hex.c_str(), uid) && cards.remove(uid);
        }
        if (ok) logAndPush("card_removed", "system", hex.c_str());
        Serial.printf("[DEBUG] removecard uid=%s ok=%d\r\n", hex.c_str(), ok);
    } else if (line.startsWith("!floodlog")) {
        // Exercises the 500-entry ring trim (docs/spec/08-event-log.md).
        // "config_changed" is the closest fit in spec 08's type list for a
        // debug-only synthetic entry; it never happens outside this command.
        for (int i = 0; i < 600; i++) {
            char detail[16];
            snprintf(detail, sizeof(detail), "flood=%d", i);
            logAndPush("config_changed", "system", detail);
        }
        uint32_t count;
        {
            IoLock lock;
            count = event_log.count();
        }
        Serial.printf("[DEBUG] floodlog done count=%u\r\n", (unsigned)count);
    } else if (line == "!logstat") {
        uint32_t count;
        {
            IoLock lock;
            count = event_log.count();
        }
        Serial.printf("[DEBUG] logstat count=%u\r\n", (unsigned)count);
    } else if (line == "!clearlog") {
        {
            IoLock lock;
            event_log.clear();
        }
        Serial.println("[DEBUG] clearlog done");
    } else {
        Serial.println("[DEBUG] unknown command");
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);

    io_mutex = xSemaphoreCreateMutex();

    feedback.begin();
    range_sensor.begin();
    nfc.begin();
    cards.begin();
    event_log.begin();

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, "", WIFI_CHANNEL);
    if (WiFi.waitForConnectResult() == WL_CONNECTED) {
        strncpy(g_ip, WiFi.localIP().toString().c_str(), sizeof(g_ip) - 1);
    }
    Serial.printf("[BOOT] alarm v0.1 ip=%s\r\n", g_ip);

    web_api.begin(&cards, &event_log, io_mutex, g_ip);
    logAndPush("boot", "system", g_ip);

    sensor_queue = xQueueCreate(32, sizeof(SensorEvent));
    // Pinned to core 1, but Arduino's own loop() task (running StateMachine::handle()/
    // Feedback::apply()/web_api's queue drain) also defaults to core 1, and
    // ESPAsyncWebServer's AsyncTCP task places itself independently of this call --
    // still not the two-core split spec 09 implies. Revisit in a later task.
    xTaskCreatePinnedToCore(sensingTask, "sensing", 4096, nullptr, 1, nullptr, 1);
}

void loop() {
    if (Serial.available()) {
        String line = Serial.readStringUntil('\n');
        line.trim();
        if (line.startsWith("!")) handleDebugLine(line);
    }

    SensorEvent ev;
    while (xQueueReceive(sensor_queue, &ev, 0) == pdTRUE) {
        std::vector<Effect> effects;
        switch (ev.kind) {
            case SensorEvent::kTick: {
                if (g_learn_active && (int32_t)(ev.now_ms - g_learn_until_ms) >= 0) g_learn_active = false;

                Input in{Input::Tick, Src::System, ev.now_ms, {}};
                state_machine.handle(in, effects);
                applyEffects(effects, ev.now_ms);

                WebStatus status;
                status.state = state_machine.state();
                uint32_t elapsed = ev.now_ms - state_machine.stateEnteredMs();
                if (status.state == State::ExitDelay) {
                    uint32_t total = (uint32_t)state_machine.tuning().exit_delay_s * 1000;
                    status.remaining_ms = elapsed < total ? total - elapsed : 0;
                } else if (status.state == State::EntryDelay) {
                    uint32_t total = (uint32_t)state_machine.tuning().entry_delay_s * 1000;
                    status.remaining_ms = elapsed < total ? total - elapsed : 0;
                }
                status.distance_cm = g_last_sample.valid ? g_last_sample.cm : 0;
                status.baseline_cm = g_baseline_cm;
                status.sensor_ok = range_sensor.sensorOk();
                status.learn_mode = g_learn_active;
                {
                    IoLock lock;
                    status.cards = (uint16_t)cards.list().size();
                }
                web_api.setStatus(status);
                break;
            }
            case SensorEvent::kRange: {
                g_last_sample = ev.range;
                Input in{Input::Range, Src::Sensor, ev.now_ms, ev.range};
                state_machine.handle(in, effects);
                applyEffects(effects, ev.now_ms);
                break;
            }
            case SensorEvent::kFault: {
                Input in{Input::Fault, Src::Sensor, ev.now_ms, {}};
                state_machine.handle(in, effects);
                applyEffects(effects, ev.now_ms);
                break;
            }
            case SensorEvent::kCard:
                handleCardEvent(ev);
                break;
        }
    }

    // A `POST /api/config` change reaches real behaviour only here: the web
    // handler runs on AsyncTCP's task and must not write the state machine
    // directly (docs/spec/13-layout.md).
    // No serial line of its own: docs/spec/16-serial.md defines no [CONFIG]
    // line, and the change is already echoed as `[LOG] type=config_changed`
    // by the handler. Verify the effect through behaviour or GET /api/config.
    Tuning tuning;
    if (web_api.takeTuning(tuning)) {
        state_machine.setTuning(tuning);
        feedback.setTuning(tuning);
    }

    WebCommand cmd;
    while (web_api.nextCommand(cmd)) {
        uint32_t now = millis();
        std::vector<Effect> effects;
        Input in{cmd.kind, Src::Web, now, {}};
        state_machine.handle(in, effects);
        applyEffects(effects, now);

        if (cmd.kind == Input::Learn) {
            for (const Effect& e : effects) {
                if (e.kind == Effect::StartLearn) {
                    g_learn_active = true;
                    g_learn_until_ms = now + (uint32_t)LEARN_MODE_S * 1000;
                    strncpy(g_learn_label, cmd.label, sizeof(g_learn_label) - 1);
                }
            }
        }
    }

    web_api.tick(millis());

    FeedbackInfo info;
    info.distance_cm = g_last_sample.valid ? g_last_sample.cm : 0;
    info.baseline_cm = g_baseline_cm;
    info.trip_cm = g_trip_cm;
    info.entry_was_fault = g_entry_was_fault;
    info.ip = g_ip;
    feedback.apply(state_machine.state(), millis(), state_machine.stateEnteredMs(), info);
}

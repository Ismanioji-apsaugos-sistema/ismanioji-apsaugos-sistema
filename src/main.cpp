#include <Arduino.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include <cstring>
#include <vector>

#include "config.h"
#include "feedback.h"
#include "nfc_reader.h"
#include "range_sensor.h"
#include "state_machine.h"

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

// Sensing + NFC polling (spec 09) lives on its own task at SAMPLE_HZ; it only
// ever pushes raw events, never touches the state machine, so there is one
// writer (this task) and one reader (loop(), on the other core) per queue.
struct SensorEvent {
    enum Kind { kTick, kRange, kFault, kCard } kind;
    RangeSample range;
    uint32_t now_ms = 0;
    char uid_hex[21] = {0};
    bool known = false;
    char label[16] = {0};
};

QueueHandle_t sensor_queue = nullptr;
uint32_t g_dropped_events = 0;

const char* findCardLabel(const char* uid_hex) {
    for (const SeedCard& c : SEED_CARDS) {
        if (strcmp(c.uid, uid_hex) == 0) return c.label;
    }
    return nullptr;
}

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
            SensorEvent ev{};
            ev.kind = SensorEvent::kCard;
            ev.now_ms = now;
            uid.toHex(ev.uid_hex);
            const char* label = findCardLabel(ev.uid_hex);
            ev.known = label != nullptr;
            if (label) strncpy(ev.label, label, sizeof(ev.label) - 1);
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

uint32_t g_log_seq = 0;
uint16_t g_baseline_cm = 0;
uint16_t g_trip_cm = 0;
bool g_entry_was_fault = false;
RangeSample g_last_sample = {0, 0, false, 0};
char g_ip[16] = "0.0.0.0";

// Turns StateMachine effects into the exact spec-16 serial lines and the
// feedback calls the steady-state Feedback::apply() can't drive by itself
// (one-shot chime, immediate buzzer cutoff).
void applyEffects(const std::vector<Effect>& effects, uint32_t now_ms) {
    for (const Effect& e : effects) {
        switch (e.kind) {
            case Effect::SetState: {
                Serial.printf("[STATE] %s->%s src=%s", stateName(e.from_state),
                              stateName(e.to_state), srcName(e.src));
                if (e.to_state == State::Armed) {
                    Serial.printf(" baseline=%u", e.baseline_cm);
                    g_baseline_cm = e.baseline_cm;
                } else if (e.to_state == State::EntryDelay) {
                    if (e.fault) {
                        Serial.print(" fault=true");
                        g_entry_was_fault = true;
                    } else {
                        Serial.printf(" d=%u", e.trip_d_cm);
                        g_trip_cm = e.trip_d_cm;
                        g_entry_was_fault = false;
                    }
                }
                Serial.println();

                if (e.to_state == State::Armed && e.from_state == State::ExitDelay) {
                    feedback.armedChime(now_ms);
                }
                if (e.to_state == State::EntryDelay && e.fault) {
                    Serial.printf("[LOG] seq=%u t=%u type=sensor_fault src=%s detail=armed_fault\n",
                                  (unsigned)++g_log_seq, (unsigned)now_ms, srcName(e.src));
                }
                if (e.to_state == State::Disarmed && e.from_state == State::Alarm) {
                    feedback.silenceBuzzer();
                }
                break;
            }
            case Effect::Log:
                Serial.printf("[LOG] seq=%u t=%u type=sensor_fault src=system detail=exit_delay_refused\n",
                              (unsigned)++g_log_seq, (unsigned)e.t_ms);
                break;
            case Effect::Beep:
                if (e.silence) feedback.silenceBuzzer();
                break;
            case Effect::StartLearn:
                break;  // learn mode is T05/T06 scope
        }
    }
}

void handleCardEvent(const SensorEvent& ev) {
    if (ev.known) {
        Serial.printf("[NFC] uid=%s result=ok\n", ev.uid_hex);
        feedback.cardAccepted(ev.now_ms, ev.label);

        Input in{};
        in.kind = (state_machine.state() == State::Disarmed) ? Input::Arm : Input::Disarm;
        in.src = Src::Card;
        in.now_ms = ev.now_ms;
        std::vector<Effect> effects;
        state_machine.handle(in, effects);
        applyEffects(effects, ev.now_ms);
    } else {
        Serial.printf("[NFC] uid=%s result=denied\n", ev.uid_hex);
        feedback.cardRejected(ev.now_ms);
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);

    feedback.begin();
    range_sensor.begin();
    nfc.begin();

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, "", WIFI_CHANNEL);
    if (WiFi.waitForConnectResult() == WL_CONNECTED) {
        strncpy(g_ip, WiFi.localIP().toString().c_str(), sizeof(g_ip) - 1);
    }
    Serial.printf("[BOOT] alarm v0.1 ip=%s\n", g_ip);

    sensor_queue = xQueueCreate(32, sizeof(SensorEvent));
    // Pinned to core 1, but Arduino's own loop() task (running StateMachine::handle()/
    // Feedback::apply()) also defaults to core 1, so this isn't yet the two-core split
    // spec 09 implies. Revisit when T06 adds the web server (spec 09 puts it on core 0).
    xTaskCreatePinnedToCore(sensingTask, "sensing", 4096, nullptr, 1, nullptr, 1);
}

void loop() {
    SensorEvent ev;
    while (xQueueReceive(sensor_queue, &ev, 0) == pdTRUE) {
        std::vector<Effect> effects;
        switch (ev.kind) {
            case SensorEvent::kTick: {
                Input in{Input::Tick, Src::System, ev.now_ms, {}};
                state_machine.handle(in, effects);
                applyEffects(effects, ev.now_ms);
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

    FeedbackInfo info;
    info.distance_cm = g_last_sample.valid ? g_last_sample.cm : 0;
    info.baseline_cm = g_baseline_cm;
    info.trip_cm = g_trip_cm;
    info.entry_was_fault = g_entry_was_fault;
    info.ip = g_ip;
    feedback.apply(state_machine.state(), millis(), state_machine.stateEnteredMs(), info);
}

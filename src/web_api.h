#pragma once

#include <Arduino.h>
#include <ESPAsyncWebServer.h>
#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

#include "card_store.h"
#include "event_log.h"
#include "state_machine.h"

// ESPAsyncWebServer routes, token auth, SSE (docs/spec/07-web-api.md). Route
// handlers run on AsyncTCP's own task, never the loop()/sensingTask tasks
// that own the state machine and the hardware, so this module only ever
// touches those through two thread-safe channels:
//  - `cmd_queue_` (a FreeRTOS queue): Arm/Disarm/Learn requests, drained by
//    main.cpp's loop() into real `StateMachine::handle()` calls.
//  - `status_mutex_`: a small cached snapshot main.cpp writes once per
//    sensor tick and handlers read for `/api/status` and the SSE `status`
//    event.
// `*cards_`/`*log_` (LittleFS-backed) are called directly from handlers, but
// only while holding `io_mutex_`, the same mutex main.cpp takes around its
// own CardStore/EventLog calls (owned by main.cpp, passed in to `begin()`).

// What a handler wants applied to the state machine. `Input` (spec 13) has
// no label field and isn't in this task's touches:, so the learn-mode label
// rides alongside it here instead of inside `Input` itself.
struct WebCommand {
    Input::Kind kind = Input::Tick;
    char label[16] = {0};
};

// Snapshot fields the web layer can't compute itself (state machine/sensor
// internals living in main.cpp, plus the card count so handlers never touch
// `io_mutex_` just to read it). Uptime is cheap enough to read directly from
// `millis()` at response time instead.
struct WebStatus {
    State state = State::Disarmed;
    uint32_t remaining_ms = 0;
    uint16_t distance_cm = 0;
    uint16_t baseline_cm = 0;
    uint16_t cards = 0;
    bool sensor_ok = true;
    bool learn_mode = false;
};

class WebApi {
  public:
    // `cards`/`log` are borrowed pointers to main.cpp's instances; `io_mutex`
    // guards both of them, shared with main.cpp's own call sites.
    void begin(CardStore* cards, EventLog* log, SemaphoreHandle_t io_mutex, const char* ip);

    // Called once per sensor tick (SAMPLE_HZ) from main.cpp's loop().
    void setStatus(const WebStatus& status);

    // Drains one queued web-originated command; false when empty. Call in a
    // loop from main.cpp's loop(), same pattern as the sensor queue.
    bool nextCommand(WebCommand& out);

    // True (once) after `POST /api/config` changed a delay/trip parameter,
    // writing the new set into `out`. main.cpp calls this every loop() and
    // forwards the result to StateMachine and Feedback -- the only path by
    // which a web config change reaches real arming/trip behaviour.
    bool takeTuning(Tuning& out);

    enum class PinResult { Ok, BadPin, LockedOut };

    // Checks `pin` against the stored hash, applying (and updating) the same
    // PIN_MAX_FAILS/PIN_LOCKOUT_S counters `/api/login` uses, and logging
    // `pin_fail`/`pin_lockout` with `src`. Public so main.cpp's serial
    // `!debug <pin>` unlock enforces the same PIN as the web UI -- spec 06
    // requires one for card management, and the debug commands can add and
    // remove cards. `pin` is never logged. Safe to call from either task.
    // `src` must be one of spec 08's four sources, so the serial caller
    // passes "system" and distinguishes itself with `detail`.
    PinResult tryPin(const char* pin, const char* src, const char* detail = "");

    // Call once per loop() iteration: paces the periodic SSE `status` push.
    void tick(uint32_t now_ms);

    // main.cpp calls this right after its own `event_log.append()` so SSE
    // `log` clients get the new line without polling. Never pass a PIN.
    void notifyLog(uint32_t seq, uint32_t t_ms, const char* type, const char* src, const char* detail);

  private:
    struct Token {
        char value[33] = {0};
        uint32_t expires_ms = 0;
    };

    AsyncWebServer server_{80};
    AsyncEventSource events_{"/events"};
    Preferences prefs_;

    CardStore* cards_ = nullptr;
    EventLog* log_ = nullptr;
    SemaphoreHandle_t io_mutex_ = nullptr;
    char ip_[16] = "0.0.0.0";

    QueueHandle_t cmd_queue_ = nullptr;

    SemaphoreHandle_t status_mutex_ = nullptr;
    WebStatus status_;

    Token tokens_[4];
    uint8_t next_token_slot_ = 0;
    // Guarded by `pin_mutex_`: `tryPin()` is reachable from AsyncTCP's task
    // (/api/login) and from loop() (serial `!debug <pin>`), so the fail
    // counter and the lockout deadline would otherwise race.
    uint8_t pin_fails_ = 0;
    uint32_t lockout_until_ms_ = 0;
    SemaphoreHandle_t pin_mutex_ = nullptr;

    // Guarded by `status_mutex_`, same as `status_`: written by the POST
    // /api/config handler on AsyncTCP's task, read by `takeTuning()` on the
    // loop() task. RAM-only by design (not persisted to NVS) -- a restart is
    // meant to come back up on config.h's defaults.
    Tuning config_;
    bool tuning_dirty_ = false;

    uint32_t last_sse_status_ms_ = 0;

    void setupRoutes();
    String buildStatusJson();
    void sendStatus(AsyncWebServerRequest* req);
    void sendConfig(AsyncWebServerRequest* req);
    void sendError(AsyncWebServerRequest* req, int code, const char* err, const char* msg);
    bool checkToken(AsyncWebServerRequest* req);
    bool checkBodySize(AsyncWebServerRequest* req, size_t max_len);
    State cachedState();
    bool cachedSensorOk();
    String newToken(uint32_t now_ms);
    void logAndPush(const char* type, const char* src, const char* detail);

    // PIN storage: salted SHA-256 in NVS (mbedtls), never logged.
    void writePinLocked(const char* pin);
    void ensurePin();
    void setPin(const char* pin);
    bool checkPin(const char* pin);
};

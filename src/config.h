#pragma once

#include <cstdint>

// The five macros below are power-on *defaults* only. At runtime they live in
// a `Tuning` (see below) that `POST /api/config` can change; read them through
// `StateMachine::tuning()` rather than using the macro, or a web-set value
// will be silently ignored. They stay macros because the host tests in
// `test/test_state_machine/` assert against them directly.
#define EXIT_DELAY_S 20
#define ENTRY_DELAY_S 5
#define TRIP_MIN_CM 20
#define TRIP_PCT 15
#define TRIP_SAMPLES 3
// Lower bound of what the ultrasonic range sensor can measure at all. Equal to
// TRIP_MIN_CM by coincidence of value, not of meaning: this one is a sensor
// limit (readings below it are reported invalid, `hcsr04.cpp`), TRIP_MIN_CM is
// the alarm's trip threshold floor and is web-tunable. Do not merge them.
#define SENSOR_MIN_CM 20
#define BASELINE_SAMPLES 20
#define SAMPLE_HZ 20
#define LEARN_MODE_S 15
#define MAX_CARDS 256
#define MAX_LOG 500
#define PIN_DEFAULT "1234"
#define PIN_MAX_FAILS 5
#define PIN_LOCKOUT_S 30
#define TOKEN_TTL_S 300
#define WIFI_SSID "Wokwi-GUEST"
#define WIFI_CHANNEL 6

// The runtime-tunable subset of the parameters above (docs/spec/04-params.md).
// `POST /api/config` validates and stores one of these; main.cpp's loop()
// drains it out of WebApi (`takeTuning()`) and pushes it into StateMachine and
// Feedback, so the web layer never writes to either of them across tasks.
// Field names match the JSON keys of `/api/config` one-for-one.
struct Tuning {
    uint16_t exit_delay_s = EXIT_DELAY_S;
    uint16_t entry_delay_s = ENTRY_DELAY_S;
    uint16_t trip_min_cm = TRIP_MIN_CM;
    uint8_t trip_pct = TRIP_PCT;
    uint8_t trip_samples = TRIP_SAMPLES;
};

struct SeedCard {
    const char* label;
    const char* uid;
};

// Filled from the UID table in PROGRESS.md (Wokwi's preset MFRC522 cards).
inline const SeedCard SEED_CARDS[] = {
    {"Alice", "01020304"},
    {"Bob", "AABBCCDD"},
};

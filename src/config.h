#pragma once

#define EXIT_DELAY_S 20
#define ENTRY_DELAY_S 5
#define TRIP_MIN_CM 20
#define TRIP_PCT 15
#define TRIP_SAMPLES 3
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

struct SeedCard {
    const char* label;
    const char* uid;
};

// Filled from the UID table in PROGRESS.md (Wokwi's preset MFRC522 cards).
inline const SeedCard SEED_CARDS[] = {
    {"Alice", "01020304"},
    {"Bob", "AABBCCDD"},
};

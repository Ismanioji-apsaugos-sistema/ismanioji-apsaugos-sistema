#pragma once

#include <Arduino.h>
#include <MFRC522.h>

struct Uid {
    uint8_t size = 0;
    uint8_t bytes[10] = {};

    bool equals(const Uid& other) const {
        if (size != other.size) return false;
        for (uint8_t i = 0; i < size; i++) {
            if (bytes[i] != other.bytes[i]) return false;
        }
        return true;
    }

    // `out` must hold at least 2*size+1 bytes.
    void toHex(char* out) const {
        for (uint8_t i = 0; i < size; i++) {
            sprintf(out + i * 2, "%02X", bytes[i]);
        }
        out[size * 2] = '\0';
    }
};

class NfcReader {
public:
    void begin();

    // Returns true when a *new* card read is available in `out`
    // (debounced: the same UID is suppressed for 1 s after a read).
    bool poll(Uid& out);

private:
    MFRC522 mfrc522_{SS_PIN, RST_PIN};

    static constexpr uint8_t SS_PIN = 10;
    static constexpr uint8_t RST_PIN = 9;
    static constexpr uint32_t DEBOUNCE_MS = 1000;

    Uid lastUid_;
    uint32_t lastReadAt_ = 0;
};

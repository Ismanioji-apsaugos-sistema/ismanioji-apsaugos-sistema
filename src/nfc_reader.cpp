#include "nfc_reader.h"

#include <SPI.h>

void NfcReader::begin() {
    SPI.begin();
    mfrc522_.PCD_Init();
}

bool NfcReader::poll(Uid& out) {
    if (!mfrc522_.PICC_IsNewCardPresent() || !mfrc522_.PICC_ReadCardSerial()) {
        return false;
    }

    Uid uid;
    uid.size = mfrc522_.uid.size;
    for (uint8_t i = 0; i < uid.size && i < sizeof(uid.bytes); i++) {
        uid.bytes[i] = mfrc522_.uid.uidByte[i];
    }
    mfrc522_.PICC_HaltA();

    uint32_t now = millis();
    if (uid.equals(lastUid_) && (now - lastReadAt_) < DEBOUNCE_MS) {
        return false;
    }

    lastUid_ = uid;
    lastReadAt_ = now;
    out = uid;

    char hex[21] = {0};
    for (uint8_t i = 0; i < uid.size; i++) {
        sprintf(hex + i * 2, "%02X", uid.bytes[i]);
    }
    Serial.printf("[NFC] uid=%s result=raw\n", hex);

    return true;
}

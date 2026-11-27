#include <Arduino.h>
#include <WiFi.h>

#include "config.h"
#include "feedback.h"
#include "nfc_reader.h"

Feedback feedback;
NfcReader nfc;

uint32_t lastCycleAt = 0;
uint8_t cycleStep = 0;

void setup() {
    Serial.begin(115200);

    feedback.begin();
    nfc.begin();

    Serial.print("Connecting to WiFi... ");
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, "", WIFI_CHANNEL);
    if (WiFi.waitForConnectResult() != WL_CONNECTED) {
        Serial.printf("WiFi Failed!\n");
    } else {
        Serial.print(" Connected! IP: ");
        Serial.println(WiFi.localIP());
    }

    Serial.println("[BOOT] alarm v0.1 peripheral test");
}

void loop() {
    // Throwaway peripheral exercise: cycle ring/oled/buzzer every 2s so a
    // human can visually confirm each peripheral in the simulator.
    uint32_t now = millis();
    if (now - lastCycleAt >= 2000) {
        lastCycleAt = now;
        switch (cycleStep) {
            case 0:
                feedback.oledShow("CYCLE 0", "ring=green", "");
                feedback.ringFill(0x00FF00);
                break;
            case 1:
                feedback.oledShow("CYCLE 1", "ring=amber", "");
                feedback.ringProgress(0.5f, 0xFFA500);
                break;
            case 2:
                feedback.oledShow("CYCLE 2", "buzzer=1kHz", "");
                feedback.buzzerTone(1000, 200);
                break;
        }
        cycleStep = (cycleStep + 1) % 3;
    }

    Uid uid;
    if (nfc.poll(uid)) {
        feedback.buzzerTone(2000, 100);
    }
}

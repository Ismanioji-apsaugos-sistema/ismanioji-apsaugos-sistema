#include <Arduino.h>
#include <WiFi.h>

#include "config.h"
#include "feedback.h"
#include "range_sensor.h"

#ifdef RANGE_SENSOR_HCSR04
#include "hcsr04.h"
Hcsr04 range;
#else
#include "lidar_uart.h"
LidarUart range;
#endif

Feedback feedback;

RangeSample sample = {0, 0, false, 0};
uint32_t lastPrintAt = 0;

void setup() {
    Serial.begin(115200);

    feedback.begin();
    range.begin();

    Serial.print("Connecting to WiFi... ");
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, "", WIFI_CHANNEL);
    if (WiFi.waitForConnectResult() != WL_CONNECTED) {
        Serial.printf("WiFi Failed!\n");
    } else {
        Serial.print(" Connected! IP: ");
        Serial.println(WiFi.localIP());
    }

    Serial.println("[BOOT] alarm v0.1 range test");
}

void loop() {
    // Throwaway harness for T02: report what the range sensor sees until the
    // state machine (T03) and the real integration (T04) take over.
    range.poll(sample);

    if (range.takeFaultEvent()) {
        Serial.println("[SENSOR] ok=false reason=sensor_fault");
    }

    uint32_t now = millis();
    if (now - lastPrintAt >= 500) {
        lastPrintAt = now;

        if (range.sensorOk()) {
            Serial.printf("[RANGE] cm=%u strength=%u valid=%s good=%u bad=%u\n", sample.cm,
                          sample.strength, sample.valid ? "true" : "false",
                          (unsigned)range.goodFrames(), (unsigned)range.badFrames());
        } else {
            Serial.printf("[RANGE] cm=0 strength=0 valid=false good=%u bad=%u\n",
                          (unsigned)range.goodFrames(), (unsigned)range.badFrames());
        }

        char line[24];
        snprintf(line, sizeof(line), "cm=%u", range.sensorOk() ? sample.cm : 0);
        feedback.oledShow("RANGE TEST", line, range.sensorOk() ? "sensor ok" : "sensor fault");
    }
}

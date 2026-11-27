#pragma once

#include <Adafruit_NeoPixel.h>
#include <Adafruit_SSD1306.h>
#include <Arduino.h>

class Feedback {
public:
    void begin();

    void ringFill(uint32_t color);
    void ringProgress(float frac, uint32_t color);
    void buzzerTone(uint16_t hz, uint16_t ms);
    void oledShow(const char* line1, const char* line2 = "", const char* line3 = "");

private:
    Adafruit_NeoPixel ring_{16, 18, NEO_GRB + NEO_KHZ800};
    Adafruit_SSD1306 oled_{128, 64, &Wire, -1};
};

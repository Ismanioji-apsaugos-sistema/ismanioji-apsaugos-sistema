#include "feedback.h"

namespace {
constexpr uint8_t BUZZER_PIN = 17;
}

void Feedback::begin() {
    ring_.begin();
    ring_.show();

    pinMode(BUZZER_PIN, OUTPUT);

    Wire.begin(4, 5);
    oled_.begin(SSD1306_SWITCHCAPVCC, 0x3C);
    oled_.clearDisplay();
    oled_.display();
}

void Feedback::ringFill(uint32_t color) {
    ring_.fill(color);
    ring_.show();
}

void Feedback::ringProgress(float frac, uint32_t color) {
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    uint16_t lit = static_cast<uint16_t>(frac * ring_.numPixels() + 0.5f);
    ring_.fill(0, 0, ring_.numPixels());
    if (lit > 0) {
        ring_.fill(color, 0, lit);
    }
    ring_.show();
}

void Feedback::buzzerTone(uint16_t hz, uint16_t ms) {
    tone(BUZZER_PIN, hz, ms);
}

void Feedback::oledShow(const char* line1, const char* line2, const char* line3) {
    oled_.clearDisplay();
    oled_.setTextSize(1);
    oled_.setTextColor(SSD1306_WHITE);
    oled_.setCursor(0, 0);
    oled_.println(line1);
    oled_.println(line2);
    oled_.println(line3);
    oled_.display();
}

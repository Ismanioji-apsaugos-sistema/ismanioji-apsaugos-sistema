#include "feedback.h"

#include <cstdio>
#include <cstring>

#include "config.h"

namespace {
constexpr uint8_t BUZZER_PIN = 17;
constexpr uint16_t RING_PIXELS = 16;

constexpr uint32_t COLOR_GREEN_DIM = 0x002800;
constexpr uint32_t COLOR_AMBER = 0xB45A00;
constexpr uint32_t COLOR_RED = 0x960000;
constexpr uint32_t COLOR_RED_BRIGHT = 0xFF0000;
constexpr uint32_t COLOR_BLUE = 0x0000C8;
constexpr uint32_t COLOR_WHITE = 0xC8C8C8;
constexpr uint32_t COLOR_OFF = 0x000000;

constexpr uint32_t ACCEPTED_OVERLAY_MS = 200;
constexpr uint32_t REJECTED_OVERLAY_MS = 400;
constexpr uint32_t CHIME_MS = 300;
}  // namespace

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

void Feedback::ringHalves(uint32_t color_a, uint32_t color_b) {
    ring_.fill(color_a, 0, RING_PIXELS / 2);
    ring_.fill(color_b, RING_PIXELS / 2, RING_PIXELS / 2);
    ring_.show();
}

void Feedback::ringProgress(float frac, uint32_t color) {
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    uint16_t lit = static_cast<uint16_t>(frac * ring_.numPixels() + 0.5f);
    ring_.fill(COLOR_OFF, 0, ring_.numPixels());
    if (lit > 0) {
        ring_.fill(color, 0, lit);
    }
    ring_.show();
}

void Feedback::cardAccepted(uint32_t now_ms, const char* label) {
    overlay_ = Overlay::Accepted;
    overlay_start_ms_ = now_ms;
    overlay_until_ms_ = now_ms + ACCEPTED_OVERLAY_MS;
    snprintf(overlay_text_, sizeof(overlay_text_), "OK %s", label);
    tone(BUZZER_PIN, 2200, 80);
}

void Feedback::cardRejected(uint32_t now_ms) {
    overlay_ = Overlay::Rejected;
    overlay_start_ms_ = now_ms;
    overlay_until_ms_ = now_ms + REJECTED_OVERLAY_MS;
    reject_beep2_at_ms_ = now_ms + 150;
    reject_beep2_done_ = false;
    snprintf(overlay_text_, sizeof(overlay_text_), "UNKNOWN CARD");
    tone(BUZZER_PIN, 300, 80);
}

void Feedback::armedChime(uint32_t now_ms) {
    chime_until_ms_ = now_ms + CHIME_MS;
    tone(BUZZER_PIN, 1500, CHIME_MS);
}

void Feedback::silenceBuzzer() {
    noTone(BUZZER_PIN);
}

void Feedback::renderRing(State state, uint32_t now_ms, uint32_t state_entered_ms) {
    if (overlay_ != Overlay::None && now_ms < overlay_until_ms_) {
        if (overlay_ == Overlay::Accepted) {
            ringFill(COLOR_WHITE);
        } else {
            uint32_t elapsed = now_ms - overlay_start_ms_;
            bool on = (elapsed / 100) % 2 == 0;
            ringFill(on ? COLOR_RED_BRIGHT : COLOR_OFF);
        }
        return;
    }
    if (overlay_ != Overlay::None) overlay_ = Overlay::None;

    uint32_t elapsed = now_ms - state_entered_ms;
    switch (state) {
        case State::Disarmed:
            ringFill(COLOR_GREEN_DIM);
            break;
        case State::ExitDelay: {
            uint32_t total = (uint32_t)tuning_.exit_delay_s * 1000;
            ringProgress((float)elapsed / (float)total, COLOR_AMBER);
            break;
        }
        case State::Armed: {
            float phase = (float)(elapsed % 2000) / 2000.0f;
            float level = (sinf(phase * 2.0f * PI) + 1.0f) / 2.0f;  // 0..1 breathing
            uint8_t r = (uint8_t)(40 + level * 140);
            ringFill(((uint32_t)r << 16));
            break;
        }
        case State::EntryDelay: {
            bool on = (elapsed / 150) % 2 == 0;
            ringFill(on ? COLOR_AMBER : COLOR_OFF);
            break;
        }
        case State::Alarm: {
            bool phase = (elapsed / 100) % 2 == 0;
            ringHalves(phase ? COLOR_RED_BRIGHT : COLOR_BLUE, phase ? COLOR_BLUE : COLOR_RED_BRIGHT);
            break;
        }
    }
}

void Feedback::renderBuzzer(State state, uint32_t now_ms, uint32_t state_entered_ms) {
    if (now_ms < chime_until_ms_) return;  // armedChime() owns the buzzer for its window

    if (overlay_ == Overlay::Rejected && !reject_beep2_done_ && now_ms >= reject_beep2_at_ms_) {
        reject_beep2_done_ = true;
        tone(BUZZER_PIN, 300, 80);
        return;
    }
    if (overlay_ != Overlay::None) return;  // card beeps already fired as one-shots

    uint32_t elapsed = now_ms - state_entered_ms;
    switch (state) {
        case State::Disarmed:
        case State::Armed:
            noTone(BUZZER_PIN);
            break;
        case State::ExitDelay: {
            uint32_t total = (uint32_t)tuning_.exit_delay_s * 1000;
            uint32_t remaining = (elapsed < total) ? (total - elapsed) : 0;
            uint32_t period = (remaining <= 5000) ? 500 : 1000;
            if (elapsed % period < 80) {
                tone(BUZZER_PIN, 1800);
            } else {
                noTone(BUZZER_PIN);
            }
            break;
        }
        case State::EntryDelay:
            if (elapsed % 250 < 60) {
                tone(BUZZER_PIN, 1800);
            } else {
                noTone(BUZZER_PIN);
            }
            break;
        case State::Alarm: {
            uint32_t t = elapsed % 1000;
            float frac = (t < 500) ? (float)t / 500.0f : (float)(1000 - t) / 500.0f;
            uint16_t freq = (uint16_t)(800 + 800 * frac);
            tone(BUZZER_PIN, freq);
            break;
        }
    }
}

void Feedback::renderOled(State state, uint32_t now_ms, uint32_t state_entered_ms,
                           const FeedbackInfo& info) {
    char line1[22] = {0};
    char line2[22] = {0};
    char line3[22] = {0};

    if (overlay_ != Overlay::None && now_ms < overlay_until_ms_) {
        strncpy(line1, overlay_text_, sizeof(line1) - 1);
        oled_.clearDisplay();
        oled_.setTextSize(1);
        oled_.setTextColor(SSD1306_WHITE);
        oled_.setCursor(0, 0);
        oled_.println(line1);
        oled_.display();
        return;
    }

    uint32_t elapsed = now_ms - state_entered_ms;
    switch (state) {
        case State::Disarmed:
            strncpy(line1, "DISARMED", sizeof(line1) - 1);
            snprintf(line2, sizeof(line2), "%s", info.ip);
            snprintf(line3, sizeof(line3), "d=%ucm", info.distance_cm);
            break;
        case State::ExitDelay: {
            uint32_t total = (uint32_t)tuning_.exit_delay_s * 1000;
            uint32_t remaining_s = (elapsed < total) ? (total - elapsed + 999) / 1000 : 0;
            snprintf(line1, sizeof(line1), "ARMING %us", (unsigned)remaining_s);
            break;
        }
        case State::Armed:
            strncpy(line1, "ARMED", sizeof(line1) - 1);
            snprintf(line2, sizeof(line2), "d=%ucm", info.distance_cm);
            snprintf(line3, sizeof(line3), "base=%ucm", info.baseline_cm);
            break;
        case State::EntryDelay: {
            uint32_t total = (uint32_t)tuning_.entry_delay_s * 1000;
            uint32_t remaining_s = (elapsed < total) ? (total - elapsed + 999) / 1000 : 0;
            snprintf(line1, sizeof(line1), "ENTER CODE %us", (unsigned)remaining_s);
            break;
        }
        case State::Alarm:
            strncpy(line1, "!! ALARM !!", sizeof(line1) - 1);
            if (info.entry_was_fault) {
                snprintf(line2, sizeof(line2), "FAULT");
            } else {
                snprintf(line2, sizeof(line2), "trig=%ucm", info.trip_cm);
            }
            break;
    }

    oled_.clearDisplay();
    oled_.setTextSize(1);
    oled_.setTextColor(SSD1306_WHITE);
    oled_.setCursor(0, 0);
    oled_.println(line1);
    oled_.println(line2);
    oled_.println(line3);
    oled_.display();
}

void Feedback::apply(State state, uint32_t now_ms, uint32_t state_entered_ms,
                      const FeedbackInfo& info) {
    renderOled(state, now_ms, state_entered_ms, info);
    renderBuzzer(state, now_ms, state_entered_ms);
    renderRing(state, now_ms, state_entered_ms);
}

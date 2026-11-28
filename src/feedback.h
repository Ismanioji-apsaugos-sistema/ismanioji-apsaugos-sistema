#pragma once

#include <Adafruit_NeoPixel.h>
#include <Adafruit_SSD1306.h>
#include <Arduino.h>

#include "state_machine.h"

// Non-blocking: every public method is driven by a `now_ms` the caller
// passes in (from `millis()`), never `delay()`. Two kinds of calls:
//  - `apply()` every loop tick, to render the steady-state pattern for `state`
//    (docs/spec/05-feedback.md's table).
//  - one-shot event methods (`cardAccepted`/`cardRejected`/`armedChime`) that
//    start a brief overlay; `apply()` keeps rendering it until it expires.
struct FeedbackInfo {
    uint16_t distance_cm = 0;
    uint16_t baseline_cm = 0;
    uint16_t trip_cm = 0;
    bool entry_was_fault = false;
    const char* ip = "";
};

class Feedback {
public:
    void begin();

    void apply(State state, uint32_t now_ms, uint32_t state_entered_ms, const FeedbackInfo& info);

    // Countdown animations are drawn against the same delays the state machine
    // counts, so a web config change has to reach both. Set from main.cpp's
    // loop(); see StateMachine::setTuning() for the threading rule.
    void setTuning(const Tuning& t) { tuning_ = t; }

    // One-shot overlays triggered by NFC events; `apply()` shows them until
    // their timer runs out, then falls back to the state pattern.
    void cardAccepted(uint32_t now_ms, const char* label);
    void cardRejected(uint32_t now_ms);

    // The single long beep spec 05 calls for at the EXIT_DELAY->ARMED
    // transition (distinct from either state's own buzzer pattern).
    void armedChime(uint32_t now_ms);

    // Immediate cutoff for the disarm-from-ALARM case, so the siren doesn't
    // ride out one more render tick's worth of ALARM buzzer pattern.
    void silenceBuzzer();

private:
    Tuning tuning_;

    Adafruit_NeoPixel ring_{16, 18, NEO_GRB + NEO_KHZ800};
    Adafruit_SSD1306 oled_{128, 64, &Wire, -1};

    enum class Overlay { None, Accepted, Rejected } overlay_ = Overlay::None;
    uint32_t overlay_start_ms_ = 0;
    uint32_t overlay_until_ms_ = 0;
    char overlay_text_[22] = {0};

    // Rejected overlay plays its 2nd of 2 beeps on a delay; this tracks
    // whether it has fired yet so apply() doesn't re-trigger it every loop.
    uint32_t reject_beep2_at_ms_ = 0;
    bool reject_beep2_done_ = false;

    uint32_t chime_until_ms_ = 0;

    void renderRing(State state, uint32_t now_ms, uint32_t state_entered_ms);
    void renderBuzzer(State state, uint32_t now_ms, uint32_t state_entered_ms);
    void renderOled(State state, uint32_t now_ms, uint32_t state_entered_ms, const FeedbackInfo& info);

    void ringFill(uint32_t color);
    void ringHalves(uint32_t color_a, uint32_t color_b);
    void ringProgress(float frac, uint32_t color);
};

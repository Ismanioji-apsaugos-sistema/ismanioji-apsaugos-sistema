#pragma once

#include <cstdint>
#include <vector>

#include "config.h"
#include "range_sensor.h"

// Pure logic, no hardware calls. Interface fixed by docs/spec/13-layout.md;
// members marked "additive" extend it without touching the three spec'd
// pieces (State, Src, Input, Effect, StateMachine::handle), same convention
// RangeSensor uses for its own additive members.

enum class State { Disarmed, ExitDelay, Armed, EntryDelay, Alarm };
enum class Src { Card, Web, Sensor, System };

struct Input {
    // Fault is additive: the only way a hardware sensor fault reaches the
    // state machine while ARMED, since invalid Range samples are specified
    // to be ignored outright (docs/spec/04-params.md) and so can never drive
    // the ARMED->ENTRY_DELAY transition that docs/spec/17-acceptance.md A11
    // requires. EXIT_DELAY's own fault path needs no such input: it is just
    // the "fewer than 5 valid samples" rule already in the baseline logic.
    enum Kind { Arm, Disarm, Tick, Range, Learn, Fault } kind;
    Src src;
    uint32_t now_ms;
    RangeSample r;
};

struct Effect {
    enum Kind { SetState, Log, Beep, StartLearn } kind = SetState;

    // SetState payload.
    State from_state = State::Disarmed;
    State to_state = State::Disarmed;
    Src src = Src::System;
    uint16_t baseline_cm = 0;  // set on ExitDelay->Armed
    uint16_t trip_d_cm = 0;    // set on a measured Armed->EntryDelay trip
    bool fault = false;        // true when Armed->EntryDelay was fault-driven, not a measured trip

    // Log payload.
    enum class LogType { SensorFault } log_type = LogType::SensorFault;
    uint32_t t_ms = 0;

    // Beep payload.
    bool silence = false;  // true: stop the buzzer (disarm from Alarm)
};

class StateMachine {
  public:
    StateMachine() = default;

    // Pure function of (state, inputs, config): no hardware, no I/O.
    // Clears `out` as its first action, so each call reports only that
    // call's effects — callers must not expect accumulation across calls.
    void handle(const Input& in, std::vector<Effect>& out);

    State state() const { return state_; }
    // Additive accessor (main.cpp/T04 needs it to animate feedback relative
    // to how long the current state has been active); no behaviour change.
    uint32_t stateEnteredMs() const { return state_entered_ms_; }

  private:
    State state_ = State::Disarmed;
    uint32_t state_entered_ms_ = 0;

    // EXIT_DELAY baseline capture. Timing is elapsed-since-`state_entered_ms_`
    // (wrap-safe under unsigned subtraction), never an absolute deadline.
    bool grace_started_ = false;  // true once the main EXIT_DELAY deadline has
                                   // passed and we're waiting out the grace window
    uint16_t baseline_samples_[BASELINE_SAMPLES] = {0};
    uint8_t baseline_count_ = 0;
    uint8_t baseline_next_ = 0;
    uint16_t baseline_cm_ = 0;

    // ARMED trip detection.
    uint8_t trip_streak_ = 0;

    void enterState(State to, Src src, uint32_t now_ms, std::vector<Effect>& out,
                     uint16_t baseline = 0, uint16_t trip_d = 0, bool fault = false);

    void handleArm(const Input& in, std::vector<Effect>& out);
    void handleDisarm(const Input& in, std::vector<Effect>& out);
    void handleTick(const Input& in, std::vector<Effect>& out);
    void handleRange(const Input& in, std::vector<Effect>& out);
    void handleFault(const Input& in, std::vector<Effect>& out);
    void handleLearn(const Input& in, std::vector<Effect>& out);

    void addBaselineSample(uint16_t cm);
    uint16_t baselineMedian() const;
    void tryFinishExitDelay(uint32_t now_ms, std::vector<Effect>& out);
};

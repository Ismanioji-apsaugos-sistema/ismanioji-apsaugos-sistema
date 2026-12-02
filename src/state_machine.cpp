#include "state_machine.h"

#include <algorithm>

// T03 step 3: minimum valid baseline samples before EXIT_DELAY may arm.
static constexpr uint8_t BASELINE_MIN_SAMPLES = 5;
// T03 step 3: extra wait after the main EXIT_DELAY deadline before refusing to arm.
static constexpr uint32_t EXIT_GRACE_MS = 5000;
static_assert(BASELINE_MIN_SAMPLES <= BASELINE_SAMPLES,
              "baseline ring buffer must hold at least the minimum sample count");

void StateMachine::enterState(State to, Src src, uint32_t now_ms, std::vector<Effect>& out,
                               uint16_t baseline, uint16_t trip_d, bool fault) {
    Effect e;
    e.kind = Effect::SetState;
    e.from_state = state_;
    e.to_state = to;
    e.src = src;
    e.baseline_cm = baseline;
    e.trip_d_cm = trip_d;
    e.fault = fault;
    out.push_back(e);

    state_ = to;
    state_entered_ms_ = now_ms;

    switch (to) {
        case State::ExitDelay:
            grace_started_ = false;
            baseline_count_ = 0;
            baseline_next_ = 0;
            break;
        case State::Armed:
            baseline_cm_ = baseline;
            trip_streak_ = 0;
            break;
        case State::EntryDelay:
            trip_streak_ = 0;
            break;
        default:
            break;
    }
}

void StateMachine::addBaselineSample(uint16_t cm) {
    baseline_samples_[baseline_next_] = cm;
    baseline_next_ = (uint8_t)((baseline_next_ + 1) % BASELINE_SAMPLES);
    if (baseline_count_ < BASELINE_SAMPLES) baseline_count_++;
}

uint16_t StateMachine::baselineMedian() const {
    uint16_t sorted[BASELINE_SAMPLES];
    for (uint8_t i = 0; i < baseline_count_; i++) sorted[i] = baseline_samples_[i];
    std::sort(sorted, sorted + baseline_count_);

    if (baseline_count_ % 2 == 1) return sorted[baseline_count_ / 2];

    uint32_t a = sorted[baseline_count_ / 2 - 1];
    uint32_t b = sorted[baseline_count_ / 2];
    return (uint16_t)((a + b) / 2);
}

void StateMachine::tryFinishExitDelay(uint32_t now_ms, std::vector<Effect>& out) {
    if (state_ != State::ExitDelay) return;
    uint32_t elapsed = now_ms - state_entered_ms_;  // wrap-safe under uint32_t arithmetic
    if (elapsed < (uint32_t)tuning_.exit_delay_s * 1000) return;

    if (baseline_count_ >= BASELINE_MIN_SAMPLES) {
        uint16_t baseline = baselineMedian();
        enterState(State::Armed, Src::System, now_ms, out, baseline);
        return;
    }

    grace_started_ = true;
    if (elapsed >= (uint32_t)tuning_.exit_delay_s * 1000 + EXIT_GRACE_MS) {
        Effect fault;
        fault.kind = Effect::Log;
        fault.log_type = Effect::LogType::SensorFault;
        fault.t_ms = now_ms;
        out.push_back(fault);
        enterState(State::Disarmed, Src::System, now_ms, out);
    }
}

void StateMachine::handleArm(const Input& in, std::vector<Effect>& out) {
    if (state_ != State::Disarmed) return;  // arm accepted only in DISARMED; double-arm is a no-op
    enterState(State::ExitDelay, in.src, in.now_ms, out);
}

void StateMachine::handleDisarm(const Input& in, std::vector<Effect>& out) {
    switch (state_) {
        case State::Disarmed:
            return;  // no-op: already disarmed
        case State::Armed:
            enterState(State::Disarmed, in.src, in.now_ms, out);
            return;
        case State::ExitDelay:
        case State::EntryDelay:
        case State::Alarm: {
            // Buzzer is active in all three states (spec 05: EXIT_DELAY,
            // ENTRY_DELAY and ALARM all beep); silence it before disarming.
            Effect beep;
            beep.kind = Effect::Beep;
            beep.silence = true;
            out.push_back(beep);
            enterState(State::Disarmed, in.src, in.now_ms, out);
            return;
        }
    }
}

void StateMachine::handleTick(const Input& in, std::vector<Effect>& out) {
    switch (state_) {
        case State::ExitDelay:
            tryFinishExitDelay(in.now_ms, out);
            break;
        case State::EntryDelay:
            if (in.now_ms - state_entered_ms_ >= (uint32_t)tuning_.entry_delay_s * 1000) {
                enterState(State::Alarm, Src::System, in.now_ms, out);
            }
            break;
        default:
            break;  // Disarmed, Armed, Alarm: Tick has no timer effect
    }
}

void StateMachine::handleRange(const Input& in, std::vector<Effect>& out) {
    if (state_ == State::ExitDelay) {
        if (in.r.valid) addBaselineSample(in.r.cm);
        tryFinishExitDelay(in.now_ms, out);
        return;
    }

    if (state_ != State::Armed) return;
    if (!in.r.valid) return;  // invalid samples neither count nor reset the streak

    uint16_t d = in.r.cm;
    uint16_t diff = (d > baseline_cm_) ? (uint16_t)(d - baseline_cm_) : (uint16_t)(baseline_cm_ - d);
    uint16_t pct = (uint16_t)(((uint32_t)baseline_cm_ * tuning_.trip_pct) / 100);
    uint16_t threshold = pct > tuning_.trip_min_cm ? pct : tuning_.trip_min_cm;

    if (diff > threshold) {
        trip_streak_++;
    } else {
        trip_streak_ = 0;
    }

    if (trip_streak_ >= tuning_.trip_samples) {
        trip_streak_ = 0;
        enterState(State::EntryDelay, Src::Sensor, in.now_ms, out, 0, d, false);
    }
}

void StateMachine::handleFault(const Input& in, std::vector<Effect>& out) {
    // The sensor reports a fault only once, so a fault late in EXIT_DELAY --
    // after BASELINE_MIN_SAMPLES valid samples were already collected -- must
    // not be ignored, or the system arms on a dead sensor and can never trip.
    // Discard the baseline instead: arming then needs enough fresh samples
    // after the sensor recovers, or tryFinishExitDelay refuses it after grace.
    if (state_ == State::ExitDelay) {
        baseline_count_ = 0;
        baseline_next_ = 0;
        return;
    }
    if (state_ != State::Armed) return;
    trip_streak_ = 0;

    Effect fault;
    fault.kind = Effect::Log;
    fault.log_type = Effect::LogType::SensorFault;
    fault.t_ms = in.now_ms;
    out.push_back(fault);

    enterState(State::EntryDelay, Src::Sensor, in.now_ms, out, 0, 0, true);
}

void StateMachine::handleLearn(const Input&, std::vector<Effect>& out) {
    // Learn mode is DISARMED-only: see PROGRESS.md Decisions for the reasoning.
    if (state_ != State::Disarmed) return;
    Effect e;
    e.kind = Effect::StartLearn;
    out.push_back(e);
}

void StateMachine::handle(const Input& in, std::vector<Effect>& out) {
    out.clear();
    switch (in.kind) {
        case Input::Arm:
            handleArm(in, out);
            break;
        case Input::Disarm:
            handleDisarm(in, out);
            break;
        case Input::Tick:
            handleTick(in, out);
            break;
        case Input::Range:
            handleRange(in, out);
            break;
        case Input::Fault:
            handleFault(in, out);
            break;
        case Input::Learn:
            handleLearn(in, out);
            break;
    }
}

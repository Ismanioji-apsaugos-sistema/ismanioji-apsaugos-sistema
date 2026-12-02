#include <unity.h>

#include <vector>

#include "state_machine.h"

void setUp() {}
void tearDown() {}

namespace {

Input mkArm(Src src, uint32_t now_ms) {
    Input in{};
    in.kind = Input::Arm;
    in.src = src;
    in.now_ms = now_ms;
    return in;
}

Input mkDisarm(Src src, uint32_t now_ms) {
    Input in{};
    in.kind = Input::Disarm;
    in.src = src;
    in.now_ms = now_ms;
    return in;
}

Input mkTick(uint32_t now_ms) {
    Input in{};
    in.kind = Input::Tick;
    in.src = Src::System;
    in.now_ms = now_ms;
    return in;
}

Input mkRange(uint32_t now_ms, uint16_t cm, bool valid = true) {
    Input in{};
    in.kind = Input::Range;
    in.src = Src::Sensor;
    in.now_ms = now_ms;
    in.r = RangeSample{cm, 1000, valid, now_ms};
    return in;
}

Input mkFault(uint32_t now_ms) {
    Input in{};
    in.kind = Input::Fault;
    in.src = Src::Sensor;
    in.now_ms = now_ms;
    return in;
}

Input mkLearn(uint32_t now_ms) {
    Input in{};
    in.kind = Input::Learn;
    in.src = Src::Web;
    in.now_ms = now_ms;
    return in;
}

// Arms at t=0, feeds BASELINE_SAMPLES valid samples at `cm`, then ticks
// exactly at the EXIT_DELAY deadline so the machine lands in ARMED with a
// baseline of `cm`. Returns the time (ms) the machine entered ARMED.
uint32_t armWithBaseline(StateMachine& sm, uint16_t cm) {
    std::vector<Effect> out;
    sm.handle(mkArm(Src::Card, 0), out);
    out.clear();
    for (int i = 0; i < BASELINE_SAMPLES; i++) {
        sm.handle(mkRange(100 + i, cm), out);
        out.clear();
    }
    uint32_t deadline = (uint32_t)EXIT_DELAY_S * 1000;
    sm.handle(mkTick(deadline), out);
    return deadline;
}

}  // namespace

// --- Transition table (docs/spec/03-states.md) ---

void test_initial_state_is_disarmed() {
    StateMachine sm;
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)sm.state());
}

void test_disarmed_arm_transitions_to_exit_delay() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkArm(Src::Card, 0), out);

    TEST_ASSERT_EQUAL(1, (int)out.size());
    TEST_ASSERT_EQUAL((int)Effect::SetState, (int)out[0].kind);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)out[0].from_state);
    TEST_ASSERT_EQUAL((int)State::ExitDelay, (int)out[0].to_state);
    TEST_ASSERT_EQUAL((int)Src::Card, (int)out[0].src);
    TEST_ASSERT_EQUAL((int)State::ExitDelay, (int)sm.state());
}

void test_exit_delay_disarm_cancels_to_disarmed() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkArm(Src::Card, 0), out);
    out.clear();

    sm.handle(mkDisarm(Src::Web, 1000), out);

    // EXIT_DELAY beeps (spec 05), so disarming from it must silence the buzzer too.
    TEST_ASSERT_EQUAL(2, (int)out.size());
    TEST_ASSERT_EQUAL((int)Effect::Beep, (int)out[0].kind);
    TEST_ASSERT_TRUE(out[0].silence);
    TEST_ASSERT_EQUAL((int)Effect::SetState, (int)out[1].kind);
    TEST_ASSERT_EQUAL((int)State::ExitDelay, (int)out[1].from_state);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)out[1].to_state);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)sm.state());
}

void test_exit_delay_timer_expires_to_armed_with_baseline() {
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 200);

    TEST_ASSERT_EQUAL((int)State::Armed, (int)sm.state());

    std::vector<Effect> out;
    sm.handle(mkTick(armedAt + 1), out);
    TEST_ASSERT_TRUE(out.empty());  // already armed, nothing more happens
}

void test_armed_disarm_returns_to_disarmed() {
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 200);

    std::vector<Effect> out;
    sm.handle(mkDisarm(Src::Card, armedAt + 500), out);

    TEST_ASSERT_EQUAL(1, (int)out.size());
    TEST_ASSERT_EQUAL((int)State::Armed, (int)out[0].from_state);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)out[0].to_state);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)sm.state());
}

void test_armed_trip_enters_entry_delay() {
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 200);

    std::vector<Effect> out;
    sm.handle(mkRange(armedAt + 50, 140), out);
    out.clear();
    sm.handle(mkRange(armedAt + 100, 140), out);
    out.clear();
    sm.handle(mkRange(armedAt + 150, 140), out);

    TEST_ASSERT_EQUAL(1, (int)out.size());
    TEST_ASSERT_EQUAL((int)Effect::SetState, (int)out[0].kind);
    TEST_ASSERT_EQUAL((int)State::Armed, (int)out[0].from_state);
    TEST_ASSERT_EQUAL((int)State::EntryDelay, (int)out[0].to_state);
    TEST_ASSERT_EQUAL((int)Src::Sensor, (int)out[0].src);
    TEST_ASSERT_EQUAL_UINT16(140, out[0].trip_d_cm);
    TEST_ASSERT_FALSE(out[0].fault);
    TEST_ASSERT_EQUAL((int)State::EntryDelay, (int)sm.state());
}

void test_entry_delay_disarm_returns_to_disarmed() {
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 200);
    std::vector<Effect> out;
    for (int i = 0; i < 3; i++) {
        sm.handle(mkRange(armedAt + 50 + i * 50, 140), out);
        out.clear();
    }
    TEST_ASSERT_EQUAL((int)State::EntryDelay, (int)sm.state());

    sm.handle(mkDisarm(Src::Card, armedAt + 300), out);
    TEST_ASSERT_EQUAL(2, (int)out.size());
    TEST_ASSERT_EQUAL((int)Effect::Beep, (int)out[0].kind);
    TEST_ASSERT_TRUE(out[0].silence);
    TEST_ASSERT_EQUAL((int)Effect::SetState, (int)out[1].kind);
    TEST_ASSERT_EQUAL((int)State::EntryDelay, (int)out[1].from_state);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)out[1].to_state);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)sm.state());
}

void test_entry_delay_timer_expires_to_alarm() {
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 200);
    std::vector<Effect> out;
    uint32_t tripAt = armedAt + 150;
    for (int i = 0; i < 3; i++) {
        sm.handle(mkRange(armedAt + 50 + i * 50, 140), out);
        out.clear();
    }
    TEST_ASSERT_EQUAL((int)State::EntryDelay, (int)sm.state());

    sm.handle(mkTick(tripAt + (uint32_t)ENTRY_DELAY_S * 1000), out);
    TEST_ASSERT_EQUAL(1, (int)out.size());
    TEST_ASSERT_EQUAL((int)State::EntryDelay, (int)out[0].from_state);
    TEST_ASSERT_EQUAL((int)State::Alarm, (int)out[0].to_state);
    TEST_ASSERT_EQUAL((int)State::Alarm, (int)sm.state());
}

void test_alarm_disarm_returns_to_disarmed_and_silences() {
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 200);
    std::vector<Effect> out;
    uint32_t tripAt = armedAt + 150;
    for (int i = 0; i < 3; i++) {
        sm.handle(mkRange(armedAt + 50 + i * 50, 140), out);
        out.clear();
    }
    sm.handle(mkTick(tripAt + (uint32_t)ENTRY_DELAY_S * 1000), out);
    out.clear();
    TEST_ASSERT_EQUAL((int)State::Alarm, (int)sm.state());

    sm.handle(mkDisarm(Src::Web, tripAt + 10000), out);

    TEST_ASSERT_EQUAL(2, (int)out.size());
    TEST_ASSERT_EQUAL((int)Effect::Beep, (int)out[0].kind);
    TEST_ASSERT_TRUE(out[0].silence);
    TEST_ASSERT_EQUAL((int)Effect::SetState, (int)out[1].kind);
    TEST_ASSERT_EQUAL((int)State::Alarm, (int)out[1].from_state);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)out[1].to_state);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)sm.state());
}

void test_alarm_tick_does_not_auto_silence() {
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 200);
    std::vector<Effect> out;
    uint32_t tripAt = armedAt + 150;
    for (int i = 0; i < 3; i++) {
        sm.handle(mkRange(armedAt + 50 + i * 50, 140), out);
        out.clear();
    }
    sm.handle(mkTick(tripAt + (uint32_t)ENTRY_DELAY_S * 1000), out);
    out.clear();

    sm.handle(mkTick(tripAt + 999999), out);
    TEST_ASSERT_TRUE(out.empty());
    TEST_ASSERT_EQUAL((int)State::Alarm, (int)sm.state());
}

// --- Double-arm refused / disarm no-op ---

void test_disarm_in_disarmed_is_noop() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkDisarm(Src::Card, 0), out);

    TEST_ASSERT_TRUE(out.empty());
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)sm.state());
}

void test_double_arm_refused_in_exit_delay() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkArm(Src::Card, 0), out);
    out.clear();

    sm.handle(mkArm(Src::Web, 100), out);
    TEST_ASSERT_TRUE(out.empty());
    TEST_ASSERT_EQUAL((int)State::ExitDelay, (int)sm.state());
}

void test_double_arm_refused_in_armed() {
    StateMachine sm;
    armWithBaseline(sm, 200);
    std::vector<Effect> out;

    sm.handle(mkArm(Src::Card, 25000), out);
    TEST_ASSERT_TRUE(out.empty());
    TEST_ASSERT_EQUAL((int)State::Armed, (int)sm.state());
}

void test_arm_refused_in_alarm() {
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 200);
    std::vector<Effect> out;
    uint32_t tripAt = armedAt + 150;
    for (int i = 0; i < 3; i++) {
        sm.handle(mkRange(armedAt + 50 + i * 50, 140), out);
        out.clear();
    }
    sm.handle(mkTick(tripAt + (uint32_t)ENTRY_DELAY_S * 1000), out);
    out.clear();

    sm.handle(mkArm(Src::Card, tripAt + 20000), out);
    TEST_ASSERT_TRUE(out.empty());
    TEST_ASSERT_EQUAL((int)State::Alarm, (int)sm.state());
}

// --- Timer boundaries ---

void test_exit_delay_timer_one_ms_before_no_transition() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkArm(Src::Card, 0), out);
    out.clear();
    for (int i = 0; i < BASELINE_SAMPLES; i++) {
        sm.handle(mkRange(100 + i, 200), out);
        out.clear();
    }

    sm.handle(mkTick((uint32_t)EXIT_DELAY_S * 1000 - 1), out);
    TEST_ASSERT_TRUE(out.empty());
    TEST_ASSERT_EQUAL((int)State::ExitDelay, (int)sm.state());
}

void test_exit_delay_timer_exact_transitions() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkArm(Src::Card, 0), out);
    out.clear();
    for (int i = 0; i < BASELINE_SAMPLES; i++) {
        sm.handle(mkRange(100 + i, 200), out);
        out.clear();
    }

    sm.handle(mkTick((uint32_t)EXIT_DELAY_S * 1000), out);
    TEST_ASSERT_EQUAL(1, (int)out.size());
    TEST_ASSERT_EQUAL((int)State::Armed, (int)out[0].to_state);
}

void test_entry_delay_timer_one_ms_before_no_transition() {
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 200);
    std::vector<Effect> out;
    uint32_t tripAt = armedAt + 150;
    for (int i = 0; i < 3; i++) {
        sm.handle(mkRange(armedAt + 50 + i * 50, 140), out);
        out.clear();
    }

    sm.handle(mkTick(tripAt + (uint32_t)ENTRY_DELAY_S * 1000 - 1), out);
    TEST_ASSERT_TRUE(out.empty());
    TEST_ASSERT_EQUAL((int)State::EntryDelay, (int)sm.state());
}

// --- millis() wrap safety (finding 1) ---

void test_exit_delay_timer_survives_millis_wrap() {
    StateMachine sm;
    std::vector<Effect> out;
    uint32_t armAt = 0xFFFFF000u;
    sm.handle(mkArm(Src::Card, armAt), out);
    out.clear();
    for (int i = 0; i < BASELINE_SAMPLES; i++) {
        sm.handle(mkRange(armAt + (uint32_t)i, 200), out);
        out.clear();
    }

    uint32_t deadline = armAt + (uint32_t)EXIT_DELAY_S * 1000;  // wraps past 0xFFFFFFFF
    sm.handle(mkTick(deadline), out);

    TEST_ASSERT_EQUAL((int)State::Armed, (int)sm.state());
    TEST_ASSERT_EQUAL(1, (int)out.size());
    TEST_ASSERT_EQUAL((int)State::Armed, (int)out[0].to_state);
    TEST_ASSERT_EQUAL_UINT16(200, out[0].baseline_cm);
}

void test_exit_delay_timer_does_not_fire_early_near_millis_wrap() {
    StateMachine sm;
    std::vector<Effect> out;
    uint32_t armAt = 0xFFFFF000u;
    sm.handle(mkArm(Src::Card, armAt), out);
    out.clear();

    sm.handle(mkTick(armAt + 100), out);
    TEST_ASSERT_TRUE(out.empty());
    TEST_ASSERT_EQUAL((int)State::ExitDelay, (int)sm.state());
}

// --- Baseline / trip logic (docs/spec/04-params.md) ---

void test_baseline_median_ignores_single_outlier() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkArm(Src::Card, 0), out);
    out.clear();
    for (int i = 0; i < BASELINE_SAMPLES - 1; i++) {
        sm.handle(mkRange(100 + i, 200), out);
        out.clear();
    }
    sm.handle(mkRange(2000, 999), out);  // single noisy outlier
    out.clear();

    sm.handle(mkTick((uint32_t)EXIT_DELAY_S * 1000), out);
    TEST_ASSERT_EQUAL(1, (int)out.size());
    TEST_ASSERT_EQUAL_UINT16(200, out[0].baseline_cm);
}

void test_exit_delay_insufficient_samples_waits_then_succeeds() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkArm(Src::Card, 0), out);
    out.clear();
    sm.handle(mkRange(5000, 200), out);
    out.clear();
    sm.handle(mkRange(10000, 200), out);
    out.clear();
    sm.handle(mkRange(15000, 200), out);
    out.clear();

    sm.handle(mkTick(20000), out);  // main deadline, only 3 valid samples
    TEST_ASSERT_TRUE(out.empty());
    TEST_ASSERT_EQUAL((int)State::ExitDelay, (int)sm.state());

    sm.handle(mkRange(21000, 200), out);  // 4th, still short
    TEST_ASSERT_TRUE(out.empty());

    sm.handle(mkRange(22000, 200), out);  // 5th: reacts immediately
    TEST_ASSERT_EQUAL(1, (int)out.size());
    TEST_ASSERT_EQUAL((int)State::Armed, (int)out[0].to_state);
    TEST_ASSERT_EQUAL_UINT16(200, out[0].baseline_cm);
}

void test_exit_delay_insufficient_samples_refused_after_grace() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkArm(Src::Card, 0), out);
    out.clear();
    sm.handle(mkRange(5000, 200), out);
    out.clear();
    sm.handle(mkRange(10000, 200), out);
    out.clear();

    // Single tick past both the main deadline and the grace window: the
    // refusal must not need a prior call to "notice" the deadline passed.
    sm.handle(mkTick(26000), out);
    TEST_ASSERT_EQUAL(2, (int)out.size());
    TEST_ASSERT_EQUAL((int)Effect::Log, (int)out[0].kind);
    TEST_ASSERT_EQUAL((int)Effect::LogType::SensorFault, (int)out[0].log_type);
    TEST_ASSERT_EQUAL((int)Effect::SetState, (int)out[1].kind);
    TEST_ASSERT_EQUAL((int)State::ExitDelay, (int)out[1].from_state);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)out[1].to_state);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)sm.state());
}

void test_exit_delay_insufficient_samples_refused_after_grace_two_calls() {
    // The two-tick path (deadline, then later grace expiry) must keep working.
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkArm(Src::Card, 0), out);
    out.clear();
    sm.handle(mkRange(5000, 200), out);
    out.clear();
    sm.handle(mkRange(10000, 200), out);
    out.clear();

    sm.handle(mkTick(20000), out);  // enters grace
    TEST_ASSERT_TRUE(out.empty());

    sm.handle(mkTick(25000), out);  // grace expires, still only 2 samples
    TEST_ASSERT_EQUAL(2, (int)out.size());
    TEST_ASSERT_EQUAL((int)Effect::Log, (int)out[0].kind);
    TEST_ASSERT_EQUAL((int)Effect::LogType::SensorFault, (int)out[0].log_type);
    TEST_ASSERT_EQUAL((int)Effect::SetState, (int)out[1].kind);
    TEST_ASSERT_EQUAL((int)State::ExitDelay, (int)out[1].from_state);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)out[1].to_state);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)sm.state());
}

void test_armed_single_noisy_sample_does_not_trip() {
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 200);
    std::vector<Effect> out;

    sm.handle(mkRange(armedAt + 50, 140), out);  // one noisy sample
    out.clear();
    sm.handle(mkRange(armedAt + 100, 200), out);
    out.clear();
    sm.handle(mkRange(armedAt + 150, 200), out);
    out.clear();
    sm.handle(mkRange(armedAt + 200, 200), out);

    TEST_ASSERT_TRUE(out.empty());
    TEST_ASSERT_EQUAL((int)State::Armed, (int)sm.state());
}

void test_armed_invalid_sample_does_not_count_or_reset_streak() {
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 200);
    std::vector<Effect> out;

    sm.handle(mkRange(armedAt + 50, 140), out);  // streak 1
    out.clear();
    sm.handle(mkRange(armedAt + 100, 0, /*valid=*/false), out);  // ignored
    out.clear();
    sm.handle(mkRange(armedAt + 150, 140), out);  // streak 2
    out.clear();
    sm.handle(mkRange(armedAt + 200, 140), out);  // streak 3: trips

    TEST_ASSERT_EQUAL(1, (int)out.size());
    TEST_ASSERT_EQUAL((int)State::EntryDelay, (int)out[0].to_state);
}

// --- Trip rule boundary (finding 5): pins `>` vs `>=` and max() vs min() ---

void test_armed_trip_at_threshold_exactly_does_not_trip() {
    // baseline 200: pct term (30) dominates TRIP_MIN_CM (20); diff == 30 == threshold.
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 200);
    std::vector<Effect> out;

    for (int i = 0; i < 5; i++) {
        sm.handle(mkRange(armedAt + 50 + (uint32_t)i * 50, 170), out);
        TEST_ASSERT_TRUE(out.empty());
        out.clear();
    }
    TEST_ASSERT_EQUAL((int)State::Armed, (int)sm.state());
}

void test_armed_trip_one_over_threshold_trips() {
    // Same baseline, diff == 31, one cm over threshold.
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 200);
    std::vector<Effect> out;

    for (int i = 0; i < 2; i++) {
        sm.handle(mkRange(armedAt + 50 + (uint32_t)i * 50, 169), out);
        out.clear();
    }
    sm.handle(mkRange(armedAt + 150, 169), out);

    TEST_ASSERT_EQUAL(1, (int)out.size());
    TEST_ASSERT_EQUAL((int)State::EntryDelay, (int)out[0].to_state);
    TEST_ASSERT_EQUAL_UINT16(169, out[0].trip_d_cm);
}

void test_armed_trip_min_cm_floor_applies_below_it_stays_armed() {
    // baseline 100: pct term (15) is below TRIP_MIN_CM (20), so TRIP_MIN_CM
    // is the applicable threshold. diff == 18, under the floor.
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 100);
    std::vector<Effect> out;

    for (int i = 0; i < 5; i++) {
        sm.handle(mkRange(armedAt + 50 + (uint32_t)i * 50, 118), out);
        TEST_ASSERT_TRUE(out.empty());
        out.clear();
    }
    TEST_ASSERT_EQUAL((int)State::Armed, (int)sm.state());
}

void test_armed_trip_min_cm_floor_applies_above_it_trips() {
    // Same baseline, diff == 21, one cm over the TRIP_MIN_CM floor.
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 100);
    std::vector<Effect> out;

    for (int i = 0; i < 2; i++) {
        sm.handle(mkRange(armedAt + 50 + (uint32_t)i * 50, 121), out);
        out.clear();
    }
    sm.handle(mkRange(armedAt + 150, 121), out);

    TEST_ASSERT_EQUAL(1, (int)out.size());
    TEST_ASSERT_EQUAL((int)State::EntryDelay, (int)out[0].to_state);
    TEST_ASSERT_EQUAL_UINT16(121, out[0].trip_d_cm);
}

void test_range_ignored_while_disarmed() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkRange(0, 200), out);

    TEST_ASSERT_TRUE(out.empty());
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)sm.state());
}

void test_range_ignored_while_entry_delay() {
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 200);
    std::vector<Effect> out;
    for (int i = 0; i < 3; i++) {
        sm.handle(mkRange(armedAt + 50 + i * 50, 140), out);
        out.clear();
    }
    TEST_ASSERT_EQUAL((int)State::EntryDelay, (int)sm.state());

    sm.handle(mkRange(armedAt + 1000, 500), out);
    TEST_ASSERT_TRUE(out.empty());
    TEST_ASSERT_EQUAL((int)State::EntryDelay, (int)sm.state());
}

// --- Sensor fault (docs/spec/17-acceptance.md A11) ---

void test_exit_delay_no_valid_samples_refuses_arming_with_sensor_fault() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkArm(Src::Card, 0), out);
    out.clear();

    sm.handle(mkTick(20000), out);  // no samples at all: enters grace
    TEST_ASSERT_TRUE(out.empty());

    sm.handle(mkTick(25000), out);
    TEST_ASSERT_EQUAL(2, (int)out.size());
    TEST_ASSERT_EQUAL((int)Effect::LogType::SensorFault, (int)out[0].log_type);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)out[1].to_state);
}

void test_armed_fault_input_transitions_to_entry_delay() {
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 200);
    std::vector<Effect> out;

    sm.handle(mkFault(armedAt + 10), out);

    TEST_ASSERT_EQUAL(2, (int)out.size());
    TEST_ASSERT_EQUAL((int)Effect::Log, (int)out[0].kind);
    TEST_ASSERT_EQUAL((int)Effect::LogType::SensorFault, (int)out[0].log_type);
    TEST_ASSERT_EQUAL(armedAt + 10, out[0].t_ms);
    TEST_ASSERT_EQUAL((int)Effect::SetState, (int)out[1].kind);
    TEST_ASSERT_EQUAL((int)State::Armed, (int)out[1].from_state);
    TEST_ASSERT_EQUAL((int)State::EntryDelay, (int)out[1].to_state);
    TEST_ASSERT_TRUE(out[1].fault);
    TEST_ASSERT_EQUAL((int)State::EntryDelay, (int)sm.state());
}

void test_fault_input_ignored_when_not_armed() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkFault(0), out);

    TEST_ASSERT_TRUE(out.empty());
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)sm.state());
}

// A fault after enough baseline samples were collected must still block
// arming: the one-shot fault event is the only signal the sensor sends.
void test_exit_delay_fault_after_baseline_refuses_arming() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkArm(Src::Card, 0), out);
    for (int i = 0; i < BASELINE_SAMPLES; i++) sm.handle(mkRange(100 + i, 200), out);
    sm.handle(mkFault(15000), out);
    TEST_ASSERT_TRUE(out.empty());
    TEST_ASSERT_EQUAL((int)State::ExitDelay, (int)sm.state());

    // Sensor stays dead: no fresh samples, so arming is refused after grace.
    sm.handle(mkTick(26000), out);
    TEST_ASSERT_EQUAL(2, (int)out.size());
    TEST_ASSERT_EQUAL((int)Effect::LogType::SensorFault, (int)out[0].log_type);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)out[1].to_state);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)sm.state());
}

// Recovery after the fault: enough fresh samples still arm, on the new baseline.
void test_exit_delay_fault_then_recovery_arms_on_fresh_baseline() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkArm(Src::Card, 0), out);
    for (int i = 0; i < BASELINE_SAMPLES; i++) sm.handle(mkRange(100 + i, 200), out);
    sm.handle(mkFault(10000), out);
    for (int i = 0; i < 5; i++) sm.handle(mkRange(12000 + i, 300), out);
    sm.handle(mkTick((uint32_t)EXIT_DELAY_S * 1000), out);
    TEST_ASSERT_EQUAL((int)State::Armed, (int)sm.state());
    TEST_ASSERT_EQUAL(300, (int)out[0].baseline_cm);
}

// --- A11's real trigger: `fault=1` on the chip drives a stream of
// `valid=false` Range samples, not a dedicated Fault input, while in
// EXIT_DELAY (finding 4). ---

void test_exit_delay_only_invalid_samples_refuses_arming_with_sensor_fault() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkArm(Src::Card, 0), out);
    out.clear();

    for (int i = 0; i < 20; i++) {
        sm.handle(mkRange(500 + (uint32_t)i * 950, 200, /*valid=*/false), out);
        out.clear();
    }

    sm.handle(mkTick(20000), out);  // deadline, 0 valid samples: enters grace
    TEST_ASSERT_TRUE(out.empty());

    sm.handle(mkTick(25000), out);  // grace expires
    TEST_ASSERT_EQUAL(2, (int)out.size());
    TEST_ASSERT_EQUAL((int)Effect::Log, (int)out[0].kind);
    TEST_ASSERT_EQUAL((int)Effect::LogType::SensorFault, (int)out[0].log_type);
    TEST_ASSERT_EQUAL((int)Effect::SetState, (int)out[1].kind);
    TEST_ASSERT_EQUAL((int)State::ExitDelay, (int)out[1].from_state);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)out[1].to_state);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)sm.state());
}

void test_exit_delay_invalid_samples_never_pad_baseline_count() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkArm(Src::Card, 0), out);
    out.clear();

    uint32_t t = 500;
    for (int i = 0; i < 4; i++) {
        sm.handle(mkRange(t, 200), out);  // valid
        out.clear();
        t += 500;
        for (int j = 0; j < 3; j++) {
            sm.handle(mkRange(t, 200, /*valid=*/false), out);  // ignored
            out.clear();
            t += 500;
        }
    }
    // 4 valid + 12 invalid samples fed: must still be short of the minimum.

    sm.handle(mkTick(20000), out);  // deadline: enters grace
    TEST_ASSERT_TRUE(out.empty());

    sm.handle(mkTick(25000), out);  // grace expires: arming refused
    TEST_ASSERT_EQUAL(2, (int)out.size());
    TEST_ASSERT_EQUAL((int)Effect::Log, (int)out[0].kind);
    TEST_ASSERT_EQUAL((int)Effect::LogType::SensorFault, (int)out[0].log_type);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)out[1].to_state);
}

// --- Learn ---

void test_learn_input_emits_start_learn_without_state_change() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkLearn(0), out);

    TEST_ASSERT_EQUAL(1, (int)out.size());
    TEST_ASSERT_EQUAL((int)Effect::StartLearn, (int)out[0].kind);
    TEST_ASSERT_EQUAL((int)State::Disarmed, (int)sm.state());
}

void test_learn_input_in_alarm_is_restricted_to_disarmed() {
    // Decision (finding 9, see PROGRESS.md): Learn is DISARMED-only.
    StateMachine sm;
    uint32_t armedAt = armWithBaseline(sm, 200);
    std::vector<Effect> out;
    uint32_t tripAt = armedAt + 150;
    for (int i = 0; i < 3; i++) {
        sm.handle(mkRange(armedAt + 50 + (uint32_t)i * 50, 140), out);
        out.clear();
    }
    sm.handle(mkTick(tripAt + (uint32_t)ENTRY_DELAY_S * 1000), out);
    out.clear();
    TEST_ASSERT_EQUAL((int)State::Alarm, (int)sm.state());

    sm.handle(mkLearn(tripAt + 20000), out);
    TEST_ASSERT_TRUE(out.empty());
    TEST_ASSERT_EQUAL((int)State::Alarm, (int)sm.state());
}

// --- handle() contract (finding 6): `out` is cleared, never accumulated ---

void test_handle_clears_out_each_call() {
    StateMachine sm;
    std::vector<Effect> out;
    sm.handle(mkArm(Src::Card, 0), out);
    TEST_ASSERT_EQUAL(1, (int)out.size());  // Arm -> ExitDelay

    sm.handle(mkDisarm(Src::Card, 100), out);  // ExitDelay -> Disarmed, beep + setstate
    TEST_ASSERT_EQUAL(2, (int)out.size());
    TEST_ASSERT_EQUAL((int)Effect::Beep, (int)out[0].kind);
    TEST_ASSERT_EQUAL((int)Effect::SetState, (int)out[1].kind);
}

// --- Runtime tuning (POST /api/config -> StateMachine::setTuning) ---

void test_tuning_defaults_match_config_macros() {
    StateMachine sm;
    TEST_ASSERT_EQUAL_UINT16(EXIT_DELAY_S, sm.tuning().exit_delay_s);
    TEST_ASSERT_EQUAL_UINT16(ENTRY_DELAY_S, sm.tuning().entry_delay_s);
    TEST_ASSERT_EQUAL_UINT16(TRIP_MIN_CM, sm.tuning().trip_min_cm);
    TEST_ASSERT_EQUAL_UINT8(TRIP_PCT, sm.tuning().trip_pct);
    TEST_ASSERT_EQUAL_UINT8(TRIP_SAMPLES, sm.tuning().trip_samples);
}

// A shortened exit_delay_s must actually arm earlier: the regression this
// guards is the web layer validating the field and then dropping it.
void test_tuning_shorter_exit_delay_arms_earlier() {
    StateMachine sm;
    Tuning t;
    t.exit_delay_s = 5;
    sm.setTuning(t);

    std::vector<Effect> out;
    sm.handle(mkArm(Src::Card, 0), out);
    out.clear();
    for (int i = 0; i < BASELINE_SAMPLES; i++) {
        sm.handle(mkRange(100 + i, 200), out);
        out.clear();
    }
    sm.handle(mkTick(5000 - 1), out);
    TEST_ASSERT_EQUAL(State::ExitDelay, sm.state());
    out.clear();
    sm.handle(mkTick(5000), out);
    TEST_ASSERT_EQUAL(State::Armed, sm.state());
}

void test_tuning_shorter_entry_delay_alarms_earlier() {
    StateMachine sm;
    Tuning t;
    t.entry_delay_s = 2;
    sm.setTuning(t);

    uint32_t armedAt = 0;
    {
        std::vector<Effect> out;
        sm.handle(mkArm(Src::Card, 0), out);
        out.clear();
        for (int i = 0; i < BASELINE_SAMPLES; i++) {
            sm.handle(mkRange(100 + i, 200), out);
            out.clear();
        }
        armedAt = (uint32_t)EXIT_DELAY_S * 1000;
        sm.handle(mkTick(armedAt), out);
    }
    TEST_ASSERT_EQUAL(State::Armed, sm.state());

    std::vector<Effect> out;
    for (int i = 0; i < TRIP_SAMPLES; i++) {
        sm.handle(mkRange(armedAt + 100 + i, 100), out);
        out.clear();
    }
    TEST_ASSERT_EQUAL(State::EntryDelay, sm.state());

    // Read the real entry time rather than recomputing it: the trip lands on
    // the TRIP_SAMPLES'th sample, not one past it.
    uint32_t entryAt = sm.stateEnteredMs();
    sm.handle(mkTick(entryAt + 2000 - 1), out);
    TEST_ASSERT_EQUAL(State::EntryDelay, sm.state());
    out.clear();
    sm.handle(mkTick(entryAt + 2000), out);
    TEST_ASSERT_EQUAL(State::Alarm, sm.state());
}

// trip_samples=1 must trip on the first breaching sample instead of the third.
void test_tuning_trip_samples_one_trips_immediately() {
    StateMachine sm;
    Tuning t;
    t.trip_samples = 1;
    sm.setTuning(t);

    uint32_t armedAt = armWithBaseline(sm, 200);
    TEST_ASSERT_EQUAL(State::Armed, sm.state());

    std::vector<Effect> out;
    sm.handle(mkRange(armedAt + 10, 100), out);
    TEST_ASSERT_EQUAL(State::EntryDelay, sm.state());
}

// trip_pct raised so the percentage term (200 * 60% = 120) dominates: a 50 cm
// change that trips on the default 15% must no longer trip.
void test_tuning_higher_trip_pct_ignores_small_change() {
    StateMachine sm;
    Tuning t;
    t.trip_pct = 60;
    sm.setTuning(t);

    uint32_t armedAt = armWithBaseline(sm, 200);
    TEST_ASSERT_EQUAL(State::Armed, sm.state());

    std::vector<Effect> out;
    for (int i = 0; i < 10; i++) {
        sm.handle(mkRange(armedAt + 10 + i, 150), out);
        out.clear();
    }
    TEST_ASSERT_EQUAL(State::Armed, sm.state());

    // 200 -> 60 is a 140 cm change, past the 120 cm threshold.
    for (int i = 0; i < TRIP_SAMPLES; i++) {
        sm.handle(mkRange(armedAt + 100 + i, 60), out);
        out.clear();
    }
    TEST_ASSERT_EQUAL(State::EntryDelay, sm.state());
}

int main() {
    UNITY_BEGIN();

    RUN_TEST(test_initial_state_is_disarmed);
    RUN_TEST(test_disarmed_arm_transitions_to_exit_delay);
    RUN_TEST(test_exit_delay_disarm_cancels_to_disarmed);
    RUN_TEST(test_exit_delay_timer_expires_to_armed_with_baseline);
    RUN_TEST(test_armed_disarm_returns_to_disarmed);
    RUN_TEST(test_armed_trip_enters_entry_delay);
    RUN_TEST(test_entry_delay_disarm_returns_to_disarmed);
    RUN_TEST(test_entry_delay_timer_expires_to_alarm);
    RUN_TEST(test_alarm_disarm_returns_to_disarmed_and_silences);
    RUN_TEST(test_alarm_tick_does_not_auto_silence);

    RUN_TEST(test_disarm_in_disarmed_is_noop);
    RUN_TEST(test_double_arm_refused_in_exit_delay);
    RUN_TEST(test_double_arm_refused_in_armed);
    RUN_TEST(test_arm_refused_in_alarm);

    RUN_TEST(test_exit_delay_timer_one_ms_before_no_transition);
    RUN_TEST(test_exit_delay_timer_exact_transitions);
    RUN_TEST(test_entry_delay_timer_one_ms_before_no_transition);
    RUN_TEST(test_exit_delay_timer_survives_millis_wrap);
    RUN_TEST(test_exit_delay_timer_does_not_fire_early_near_millis_wrap);

    RUN_TEST(test_baseline_median_ignores_single_outlier);
    RUN_TEST(test_exit_delay_insufficient_samples_waits_then_succeeds);
    RUN_TEST(test_exit_delay_insufficient_samples_refused_after_grace);
    RUN_TEST(test_exit_delay_insufficient_samples_refused_after_grace_two_calls);
    RUN_TEST(test_armed_single_noisy_sample_does_not_trip);
    RUN_TEST(test_armed_invalid_sample_does_not_count_or_reset_streak);
    RUN_TEST(test_armed_trip_at_threshold_exactly_does_not_trip);
    RUN_TEST(test_armed_trip_one_over_threshold_trips);
    RUN_TEST(test_armed_trip_min_cm_floor_applies_below_it_stays_armed);
    RUN_TEST(test_armed_trip_min_cm_floor_applies_above_it_trips);
    RUN_TEST(test_range_ignored_while_disarmed);
    RUN_TEST(test_range_ignored_while_entry_delay);

    RUN_TEST(test_exit_delay_no_valid_samples_refuses_arming_with_sensor_fault);
    RUN_TEST(test_armed_fault_input_transitions_to_entry_delay);
    RUN_TEST(test_fault_input_ignored_when_not_armed);
    RUN_TEST(test_exit_delay_fault_after_baseline_refuses_arming);
    RUN_TEST(test_exit_delay_fault_then_recovery_arms_on_fresh_baseline);
    RUN_TEST(test_exit_delay_only_invalid_samples_refuses_arming_with_sensor_fault);
    RUN_TEST(test_exit_delay_invalid_samples_never_pad_baseline_count);

    RUN_TEST(test_learn_input_emits_start_learn_without_state_change);
    RUN_TEST(test_learn_input_in_alarm_is_restricted_to_disarmed);

    RUN_TEST(test_handle_clears_out_each_call);

    RUN_TEST(test_tuning_defaults_match_config_macros);
    RUN_TEST(test_tuning_shorter_exit_delay_arms_earlier);
    RUN_TEST(test_tuning_shorter_entry_delay_alarms_earlier);
    RUN_TEST(test_tuning_trip_samples_one_trips_immediately);
    RUN_TEST(test_tuning_higher_trip_pct_ignores_small_change);

    return UNITY_END();
}

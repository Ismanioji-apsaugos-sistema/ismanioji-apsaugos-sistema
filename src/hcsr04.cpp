#include "hcsr04.h"

Hcsr04::Hcsr04(int trig_pin, int echo_pin) : trig_pin_(trig_pin), echo_pin_(echo_pin) {}

bool Hcsr04::begin() {
    pinMode(trig_pin_, OUTPUT);
    digitalWrite(trig_pin_, LOW);
    pinMode(echo_pin_, INPUT);
    last_ping_ms_ = 0;
    last_echo_ms_ = millis();
    sensor_ok_ = false;
    fault_pending_ = false;
    fault_logged_ = false;
    return true;
}

bool Hcsr04::poll(RangeSample& out) {
    uint32_t now = millis();
    bool got_sample = false;

    if ((uint32_t)(now - last_ping_ms_) >= HCSR04_PERIOD_MS) {
        last_ping_ms_ = now;

        // 10 us trigger pulse, then block until the echo returns. pulseIn is
        // blocking, which is why the LiDAR is the default sensor.
        digitalWrite(trig_pin_, HIGH);
        delayMicroseconds(10);
        digitalWrite(trig_pin_, LOW);

        uint32_t echo_us = pulseIn(echo_pin_, HIGH, HCSR04_TIMEOUT_US);
        if (echo_us > 0) {
            good_frames_++;
            last_echo_ms_ = millis();
            sensor_ok_ = true;
            fault_logged_ = false;
            fault_pending_ = false;  // the fault healed before anyone read it

            uint32_t cm = echo_us / 58;  // 343 m/s, round trip
            out.cm = (uint16_t)(cm > 0xFFFF ? 0xFFFF : cm);
            out.strength = 1000;  // no strength reading on this part
            // SENSOR_MIN_CM, not TRIP_MIN_CM: this is the part's measurement
            // floor, not the alarm threshold (which is web-tunable and would
            // otherwise change what counts as a valid reading).
            out.valid = out.cm >= SENSOR_MIN_CM && out.cm <= HCSR04_MAX_CM;
            out.ms = last_echo_ms_;
            got_sample = true;
        } else {
            bad_frames_++;  // no echo came back inside the timeout
        }
    }

    if ((uint32_t)(millis() - last_echo_ms_) > HCSR04_FAULT_MS) {
        sensor_ok_ = false;
        if (!fault_logged_) {
            fault_pending_ = true;
            fault_logged_ = true;
        }
    }

    return got_sample;
}

bool Hcsr04::takeFaultEvent() {
    bool pending = fault_pending_;
    fault_pending_ = false;
    return pending;
}

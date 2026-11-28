#pragma once

#include <Arduino.h>

#include "config.h"
#include "range_sensor.h"

// Fallback ultrasonic range sensor, kept for comparison with the LiDAR.
// Only built when -DRANGE_SENSOR_HCSR04 is set; the part is not in
// diagram.json, so add it back before using this driver in simulation.
#define HCSR04_TRIG_PIN 15
#define HCSR04_ECHO_PIN 16
#define HCSR04_PERIOD_MS 50       // 20 Hz, matches SAMPLE_HZ
#define HCSR04_TIMEOUT_US 25000u  // ~4 m round trip
#define HCSR04_FAULT_MS 500
#define HCSR04_MAX_CM 400  // top of the part's usable range

class Hcsr04 : public RangeSensor {
  public:
    explicit Hcsr04(int trig_pin = HCSR04_TRIG_PIN, int echo_pin = HCSR04_ECHO_PIN);

    bool begin() override;
    bool poll(RangeSample& out) override;
    bool sensorOk() const override { return sensor_ok_; }

    bool takeFaultEvent() override;

    // Named like the LiDAR's counters so the harness prints either driver.
    // An echo within the timeout counts as good, a timeout as bad.
    uint32_t badFrames() const { return bad_frames_; }
    uint32_t goodFrames() const { return good_frames_; }

  private:
    int trig_pin_;
    int echo_pin_;
    uint32_t last_ping_ms_ = 0;
    uint32_t last_echo_ms_ = 0;
    uint32_t good_frames_ = 0;
    uint32_t bad_frames_ = 0;
    bool sensor_ok_ = false;
    bool fault_pending_ = false;
    bool fault_logged_ = false;
};

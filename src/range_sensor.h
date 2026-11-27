#pragma once

#include <stdint.h>

// Fixed interface from docs/spec/13-layout.md so the range drivers
// (lidar_uart, hcsr04) are interchangeable.
struct RangeSample {
    uint16_t cm;
    uint16_t strength;
    bool valid;
    uint32_t ms;
};

class RangeSensor {
  public:
    virtual bool begin() = 0;
    // Returns true when a fresh sample was produced in this call.
    virtual bool poll(RangeSample&) = 0;
    virtual ~RangeSensor() {}

    // Additive to the spec interface (default: always healthy). False when the
    // sensor itself stopped answering, not merely when a reading is invalid.
    virtual bool sensorOk() const { return true; }
};

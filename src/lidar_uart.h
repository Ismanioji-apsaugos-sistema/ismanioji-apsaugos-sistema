#pragma once

#include <Arduino.h>

#include "config.h"
#include "range_sensor.h"

// TF-Luna-style UART LiDAR (the `tf-luna-sim` custom chip in simulation).
#define LIDAR_RX_PIN 6  // ESP32 RX  <- chip TX
#define LIDAR_TX_PIN 7  // ESP32 TX  -> chip RX (unused by the part)
#define LIDAR_BAUD 115200
#define LIDAR_FRAME_LEN 9
// No checksum-good frame for this long means the sensor is gone.
#define LIDAR_FAULT_MS 500
// The chip sends frames at 100 Hz; samples are handed out at SAMPLE_HZ so both
// range drivers feed the state machine at the same rate.
#define LIDAR_SAMPLE_PERIOD_MS (1000 / SAMPLE_HZ)

class LidarUart : public RangeSensor {
  public:
    explicit LidarUart(HardwareSerial& port = Serial1, int rx_pin = LIDAR_RX_PIN,
                       int tx_pin = LIDAR_TX_PIN);

    bool begin() override;
    bool poll(RangeSample& out) override;
    bool sensorOk() const override { return sensor_ok_; }

    // True once per transition into the faulty state, so the caller can log
    // `sensor_fault` exactly once.
    bool takeFaultEvent() override;
    uint32_t badFrames() const { return bad_frames_; }
    uint32_t goodFrames() const { return good_frames_; }

  private:
    HardwareSerial& port_;
    int rx_pin_;
    int tx_pin_;
    uint8_t buf_[LIDAR_FRAME_LEN];
    uint8_t len_ = 0;
    uint32_t last_frame_ms_ = 0;
    uint32_t last_sample_ms_ = 0;
    uint32_t good_frames_ = 0;
    uint32_t bad_frames_ = 0;
    bool sensor_ok_ = false;
    bool fault_pending_ = false;
    bool fault_logged_ = false;
};

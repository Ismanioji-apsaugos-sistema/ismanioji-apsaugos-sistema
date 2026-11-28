#include "lidar_uart.h"

LidarUart::LidarUart(HardwareSerial& port, int rx_pin, int tx_pin)
    : port_(port), rx_pin_(rx_pin), tx_pin_(tx_pin) {}

bool LidarUart::begin() {
    port_.begin(LIDAR_BAUD, SERIAL_8N1, rx_pin_, tx_pin_);
    len_ = 0;
    last_frame_ms_ = millis();
    // Back-date the sample window so the first good frame is handed out.
    last_sample_ms_ = last_frame_ms_ - LIDAR_SAMPLE_PERIOD_MS;
    sensor_ok_ = false;
    fault_pending_ = false;
    fault_logged_ = false;
    return true;
}

bool LidarUart::poll(RangeSample& out) {
    bool got_sample = false;

    while (port_.available() > 0) {
        uint8_t byte = (uint8_t)port_.read();

        // Resync: the frame starts with 0x59 0x59, so any other byte while we
        // are looking for the header is discarded.
        if (len_ < 2 && byte != 0x59) {
            len_ = 0;
            continue;
        }

        buf_[len_++] = byte;
        if (len_ < LIDAR_FRAME_LEN) {
            continue;
        }
        len_ = 0;

        uint32_t sum = 0;
        for (int i = 0; i < LIDAR_FRAME_LEN - 1; i++) {
            sum += buf_[i];
        }
        if ((uint8_t)(sum & 0xFF) != buf_[LIDAR_FRAME_LEN - 1]) {
            bad_frames_++;
            continue;  // drop the frame and resync on the next header
        }

        good_frames_++;
        // A checksum-good frame means the sensor is alive even if the reading
        // itself is invalid (out of range gives strength 0).
        last_frame_ms_ = millis();
        sensor_ok_ = true;
        fault_logged_ = false;  // re-arm the one-shot fault report
        fault_pending_ = false;  // the fault healed before anyone read it

        // The chip frames at 100 Hz but the state machine counts samples at
        // SAMPLE_HZ, so only one frame per window becomes a sample. Draining
        // continues regardless, otherwise the RX buffer overflows.
        if ((uint32_t)(last_frame_ms_ - last_sample_ms_) < LIDAR_SAMPLE_PERIOD_MS) {
            continue;
        }
        last_sample_ms_ = last_frame_ms_;

        out.cm = (uint16_t)(buf_[2] | (buf_[3] << 8));
        out.strength = (uint16_t)(buf_[4] | (buf_[5] << 8));
        out.valid = out.strength > 0;
        out.ms = last_frame_ms_;
        got_sample = true;
    }

    if ((uint32_t)(millis() - last_frame_ms_) > LIDAR_FAULT_MS) {
        sensor_ok_ = false;
        if (!fault_logged_) {
            fault_pending_ = true;
            fault_logged_ = true;
        }
    }

    return got_sample;
}

bool LidarUart::takeFaultEvent() {
    bool pending = fault_pending_;
    fault_pending_ = false;
    return pending;
}

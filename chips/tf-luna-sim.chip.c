// TF-Luna-style UART LiDAR simulator for Wokwi (see docs/spec/14-lidar-chip.md).
//
// Pushes a 9-byte frame at 100 Hz on the TX pin:
//   0x59 0x59 DIST_L DIST_H STR_L STR_H TEMP_L TEMP_H CHK
// CHK is the low byte of the sum of the first 8 bytes, DIST is in cm,
// temperature is encoded as (celsius + 256) * 8.
//
// Live controls: distance, strength, noise, fault.
#include "wokwi-api.h"

#include <stdlib.h>

#define BAUD_RATE 115200
#define FRAME_PERIOD_US 10000  // 100 Hz
#define FRAME_LEN 9
#define DIST_MIN_CM 20
#define DIST_MAX_CM 800
#define TEMP_RAW ((25 + 256) * 8)  // ~25 C in the datasheet's encoding
// With noise > 0, every Nth frame also gets a corrupted checksum so the
// firmware's drop-and-resync path is exercised.
#define GARBLE_EVERY 10

typedef struct {
  uart_dev_t uart;
  uint32_t attr_distance;
  uint32_t attr_strength;
  uint32_t attr_noise;
  uint32_t attr_fault;
  uint32_t rng;
  uint32_t frames;
  uint8_t frame[FRAME_LEN];
} chip_state_t;

// xorshift32: self-contained so simulation runs stay reproducible.
static uint32_t next_random(chip_state_t *chip) {
  uint32_t x = chip->rng;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  chip->rng = x;
  return x;
}

static void on_tick(void *user_data) {
  chip_state_t *chip = (chip_state_t *)user_data;

  if (attr_read(chip->attr_fault)) {
    return;  // faulty sensor: stay silent so the firmware times out
  }

  int32_t distance = (int32_t)attr_read(chip->attr_distance);
  uint32_t strength = attr_read(chip->attr_strength);
  uint32_t noise = attr_read(chip->attr_noise);

  if (noise > 0) {
    distance += (int32_t)(next_random(chip) % (2 * noise + 1)) - (int32_t)noise;
    if (distance < 0) {
      distance = 0;
    }
  }

  if (distance < DIST_MIN_CM || distance > DIST_MAX_CM) {
    strength = 0;  // out of range: the real part reports an invalid reading
  }
  if (distance > 0xFFFF) {
    distance = 0xFFFF;
  }
  if (strength > 0xFFFF) {
    strength = 0xFFFF;
  }

  uint8_t *frame = chip->frame;
  frame[0] = 0x59;
  frame[1] = 0x59;
  frame[2] = (uint8_t)(distance & 0xFF);
  frame[3] = (uint8_t)((distance >> 8) & 0xFF);
  frame[4] = (uint8_t)(strength & 0xFF);
  frame[5] = (uint8_t)((strength >> 8) & 0xFF);
  frame[6] = (uint8_t)(TEMP_RAW & 0xFF);
  frame[7] = (uint8_t)((TEMP_RAW >> 8) & 0xFF);

  uint32_t sum = 0;
  for (int i = 0; i < FRAME_LEN - 1; i++) {
    sum += frame[i];
  }
  frame[8] = (uint8_t)(sum & 0xFF);

  chip->frames++;
  if (noise > 0 && chip->frames % GARBLE_EVERY == 0) {
    frame[8] ^= 0xFF;  // corrupt the checksum of this frame
  }

  // Returns false while the previous frame is still on the wire; at 100 Hz and
  // 115200 baud that never happens, and skipping a frame is harmless anyway.
  uart_write(chip->uart, frame, FRAME_LEN);
}

static void on_uart_rx(void *user_data, uint8_t byte) {
  // The real part accepts 0x5A configuration commands; this chip ignores them.
  (void)user_data;
  (void)byte;
}

static void on_uart_write_done(void *user_data) {
  // Frames are paced by the timer, not chained from here.
  (void)user_data;
}

void chip_init(void) {
  chip_state_t *chip = (chip_state_t *)calloc(1, sizeof(chip_state_t));
  if (!chip) {
    return;  // out of memory: a dereference here would trap with no diagnostic
  }
  chip->rng = 0x1a2b3c4d;

  chip->attr_distance = attr_init("distance", 200);
  chip->attr_strength = attr_init("strength", 1000);
  chip->attr_noise = attr_init("noise", 0);
  chip->attr_fault = attr_init("fault", 0);

  const uart_config_t uart_config = {
      .user_data = chip,
      // TX is the pin this chip *drives* (uart_config_t.tx in wokwi-api.h), so
      // it has to be an OUTPUT -- as an input the chip could never put a frame
      // on the wire, uart_write() went nowhere, and the ESP saw no bytes at
      // all: arming then always failed the "5 valid baseline samples" check
      // with `sensor_fault/exit_delay_refused`. RX idles high, hence pull-up.
      .rx = pin_init("RX", INPUT_PULLUP),
      .tx = pin_init("TX", OUTPUT),
      .baud_rate = BAUD_RATE,
      .rx_data = on_uart_rx,
      .write_done = on_uart_write_done,
  };
  chip->uart = uart_init(&uart_config);

  const timer_config_t timer_config = {
      .user_data = chip,
      .callback = on_tick,
  };
  timer_t timer = timer_init(&timer_config);
  timer_start(timer, FRAME_PERIOD_US, true);
}

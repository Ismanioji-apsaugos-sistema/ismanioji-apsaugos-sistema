## 14. Custom LiDAR chip: `tf-luna-sim`

Emulates a TF-Luna-style UART LiDAR so the firmware driver is the same one a real module would use.

- **Pins (chip.json):** `VCC`, `GND`, `TX` (to ESP RX, GPIO 6), `RX` (from ESP TX, GPIO 7, unused but wired).
- **UART:** 115200 8N1. Chip pushes a 9-byte frame every 10 ms (100 Hz). Frame layout (from memory of the TF-Luna datasheet, so verify against it): `0x59 0x59 DIST_L DIST_H STR_L STR_H TEMP_L TEMP_H CHK`, where `CHK` is the low byte of the sum of the first 8 bytes, `DIST` is in cm and `STR` is signal strength.
- **Attributes (editable live in the simulator UI):** `distance` (cm, default 200, range 0-800), `strength` (default 1000), `noise` (cm, default 0; adds +/- random jitter to test debouncing), `fault` (0/1; when 1 sends no frames, to test `sensor_fault`).
- **Out-of-range:** `distance` under 20 or over 800 sends `strength = 0` (invalid, like the real part).
- **Build:** `wokwi-cli chip compile chips/tf-luna-sim.chip.c -o chips/tf-luna-sim.chip.wasm` (downloads the WASI SDK; needs network). Register in `wokwi.toml` with a `[[chip]]` entry (`name = 'tf-luna-sim'`, `binary = 'chips/tf-luna-sim.chip.wasm'`) and use part type `chip-tf-luna-sim` in `diagram.json`.
- **Unverified, read the docs first:** the `controls` schema for sliders is at `https://docs.wokwi.com/chips-api/chip-json#controls`, and the UART/timer/attribute function signatures are under `https://docs.wokwi.com/chips-api/`. The UART `uart_write` returns false while a previous write is still in flight, so send the next frame from `write_done` or a timer, not in a tight loop.
- **Driver (`lidar_uart`):** resync on `0x59 0x59`, verify checksum, drop bad frames, and mark `valid=false` when `strength == 0`. If no valid frame arrives for 500 ms, report `sensor_ok=false` and log `sensor_fault` once.
- **Behaviour while the sensor is faulty:** DISARMED works as normal. Arming is refused (409 `sensor_fault`, two low beeps). If it faults while ARMED, go straight to ENTRY_DELAY **[default]**, which is the fail-safe choice.

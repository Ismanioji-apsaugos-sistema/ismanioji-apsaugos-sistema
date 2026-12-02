# NFC Security System (ESP32-S3, Wokwi)

University demo: an NFC-card / web-UI armable alarm, simulated on an ESP32-S3
in Wokwi. Arm/disarm by card or browser, exit/entry delays, a range sensor
trips the alarm while armed, OLED + light ring + buzzer feedback, a web UI
with live status and a persistent event log. See `SPEC.md` for the full spec
and `PROGRESS.md` for task status.

## Hardware (simulated)

ESP32-S3 + MFRC522 RFID/NFC reader (SPI) + SSD1306 OLED (I2C) + WS2812 light
ring + buzzer + range sensor. The range sensor is a stand-in for a real LiDAR:
the `tf-luna-sim` UART custom chip (default), or an HC-SR04 driver when built
with `-DRANGE_SENSOR_HCSR04` (that part is not in `diagram.json`). Pin map:
`diagram.json`.

## First run

```
nix develop            # enters the dev shell (Nix + flakes)
wokwi-install           # first time only, installs wokwi-cli into the shell
```

`WOKWI_CLI_TOKEN` (VS Code extension license, not a CI token — see below)
goes in `.envrc.local`, which is git-ignored.

### Windows / macOS (no Nix)

Verified on Windows 11 (2026-12-02); macOS uses the same steps.

1. **PlatformIO Core**: `python -m pip install --user platformio` (or the
   PlatformIO VS Code extension). If `pio` is not on PATH, use
   `python -m platformio` wherever this README says `pio`.
2. **Wokwi CLI** (only needed to compile the LiDAR chip and lint): download
   `wokwi-cli-win-x64.exe` / `wokwi-cli-macos-arm64` / `-macos-x64` from
   https://github.com/wokwi/wokwi-cli/releases.
3. **Compile the custom chip** (the `.wasm` is git-ignored, so every fresh
   clone needs this once; it downloads WASI-SDK on first use):
   `wokwi-cli chip compile chips/tf-luna-sim.chip.c -o chips/tf-luna-sim.chip.wasm`
4. `pio run`, then in VS Code with the Wokwi extension: F1 → "Wokwi: Start
   Simulator".

`pio test -e native` needs a host C++ compiler (`g++`/`clang++` on PATH; on
Windows e.g. MSYS2/MinGW, on macOS the Xcode command line tools).

The ESP32 platform is pinned (`espressif32@8.0.0`): 9.0.0 moved to Arduino
core 4 / ESP-IDF 6, which no longer provides `<mbedtls/sha256.h>`.

## Build

```
pio run 2>&1 | tail -40
```

## Simulate

**VS Code (the supported path):** open this folder in VS Code with the
[Wokwi extension](https://marketplace.visualstudio.com/items?itemName=wokwi.wokwi-vscode),
press F1 → "Wokwi: Start Simulator". Web UI at `http://localhost:8180`.

`wokwi.toml` boots `.pio/build/esp32-s3/flash.bin` — a merged image of
bootloader + partition table (`partitions.csv`) + app + a formatted LittleFS
image built from `data/`. `pio run` regenerates it via
`scripts/merge_flash.py`. The app-only `firmware.bin` will *not* work: Wokwi
substitutes its own partition table for it, which has no `spiffs` entry.
Note the simulator gives this board a **4 MB** flash chip despite the `-N8`
board name, which is what `partitions.csv` is sized against.

**CLI:** `wokwi-cli . --timeout 20000 --scenario test/scenarios/<name>.test.yaml`
lints and can run scenarios, but **running** one needs a paid Wokwi CI token;
the free plan this project uses returns `API Error: Unauthorized`. Use
`wokwi-cli lint` to validate `diagram.json` without a token.

## Test

```
pio test -e native 2>&1 | tail -40     # host unit tests (state machine)
pytest test/api 2>&1 | tail -40        # REST API tests, need a running sim
```

`test/scenarios/*.test.yaml` are headless Wokwi scenarios (same CI-token
limitation as above). Every sim-dependent check also has a manual-run twin
under `docs/manual-tests/*.md` — run those by hand in the VS Code simulator.
`test/README.md` maps spec acceptance criteria to tests.

## API

REST + SSE on the simulated device, summarized in `test/README.md` and
`docs/spec/16-serial.md` (serial log format). Login required for arm/disarm;
GET endpoints are open.

## Known limitations

- **UID-based card auth is clonable.** A PN532 only reads the UID in this
  demo; no cryptographic card auth.
- **Plain HTTP, no TLS.** Fine for a simulated local demo, not for real use.
- **Wokwi's simulated flash resets on simulator restart.** Cards/log added
  during a session do not survive a "Wokwi: Start Simulator" relaunch (they
  do survive a `!reboot` debug command within the same session).
- **The range sensor is a stand-in for a real LiDAR**, not a real one: either
  an HC-SR04 ultrasonic chip or a UART LiDAR custom chip, both simulated.
- **Runtime config is RAM-only.** `POST /api/config`'s delay/trip changes
  take effect immediately but are not persisted, so a restart comes back up
  on `config.h`'s defaults.
- **The serial console is a privileged interface.** `!debug <pin>` unlocks
  commands that can add/remove cards and clear the event log. It takes the
  same PIN and lockout as the web UI, but anyone with physical serial access
  can attempt it.

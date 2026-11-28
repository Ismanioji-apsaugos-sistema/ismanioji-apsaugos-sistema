# NFC Security System (ESP32-S3, Wokwi)

University demo: an NFC-card / web-UI armable alarm, simulated on an ESP32-S3
in Wokwi. Arm/disarm by card or browser, exit/entry delays, a range sensor
trips the alarm while armed, OLED + light ring + buzzer feedback, a web UI
with live status and a persistent event log. See `SPEC.md` for the full spec
and `PROGRESS.md` for task status.

## Hardware (simulated)

ESP32-S3 + PN532 NFC reader (I2C) + OLED (I2C) + WS2812 light ring + buzzer +
range sensor. The range sensor is a stand-in for a real LiDAR: either an
HC-SR04 ultrasonic chip (`-DRANGE_SENSOR_HCSR04`, default) or a UART LiDAR
chip, selectable in `platformio.ini`. Pin map: `diagram.json`.

## First run

```
nix develop            # enters the dev shell (Nix + flakes)
wokwi-install           # first time only, installs wokwi-cli into the shell
```

`WOKWI_CLI_TOKEN` (VS Code extension license, not a CI token — see below)
goes in `.envrc.local`, which is git-ignored.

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

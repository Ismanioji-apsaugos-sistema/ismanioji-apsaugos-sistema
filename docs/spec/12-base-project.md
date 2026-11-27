## 12. Base project (start here, do not start from scratch)

Start from Wokwi's official **`wokwi/esp32-async-web-server-example`** (PlatformIO, ESPAsyncWebServer, simulated at `http://localhost:8180`). It is the same stack and the same port forward this project uses. I could read its README but not clone it, so the file contents are unchecked.

1. Clone it, build it with `pio run`, simulate it in VS Code, and confirm `http://localhost:8180` loads and the LED buttons work. **This is the free-tier smoke test. If it fails, stop and report, then use the serial-bridge fallback (section 11).**
2. Copy its `lib_deps` versions into `platformio.ini` as the known-good baseline. Our `platformio.ini` uses the `mathieucarbou` ESPAsyncWebServer fork, so switch only if the original fails on ESP32-S3.
3. It targets a classic ESP32, so change the board in `platformio.ini`, `wokwi.toml` and `diagram.json` to `esp32-s3-devkitc-1`.
4. Keep its `[[net.forward]]` block exactly.

Also useful, as references: `wokwi/esp32-ntp-clock` (NTP), `wokwi/platform-io-esp32-http-client` (shows a `*.test.yaml` scenario run by `wokwi-cli`), `wokwi/inverter-chip` (custom chip project layout).

## 2. Hardware (native Wokwi parts, plus one custom chip)

| Role | Part (Wokwi type) | Notes |
|---|---|---|
| Logic + web server ("mini computer") | ESP32-S3 DevKitC-1 (`board-esp32-s3-devkitc-1`) | Strongest WiFi-capable board Wokwi supports: dual-core 240 MHz. Wokwi has no Linux SBC. |
| NFC reader | MFRC522 (`board-mfrc522`), SPI | 13.56 MHz MIFARE UID reads. No NDEF/PN532 features. Real hardware: same part. |
| LiDAR | **Custom Wokwi chip** `chip-tf-luna-sim` (UART, TF-Luna-style protocol), see section 14 | Wokwi has no ToF/LiDAR part, so we emulate one. Firmware uses only the `RangeSensor` interface. HC-SR04 (`wokwi-hc-sr04`) stays as a build-flag fallback (`-DRANGE_SENSOR_HCSR04`). |
| Display | SSD1306 128x64 OLED, I2C (`board-ssd1306`) | Status, countdown, distance, IP. |
| Light | NeoPixel ring, 16 px (`wokwi-neopixel-ring`) | Colour/animation per state. |
| Sound | Piezo buzzer (`wokwi-buzzer`) | Driven with LEDC tone. |

### Pin map (ESP32-S3)

| Signal | GPIO |
|---|---|
| MFRC522 SDA/SS, SCK, MOSI, MISO, RST | 10, 12, 11, 13, 9 |
| OLED SDA, SCL | 4, 5 |
| LiDAR UART1: ESP RX <- chip TX, ESP TX -> chip RX | 6, 7 |
| HC-SR04 TRIG, ECHO (fallback only) | 15, 16 |
| NeoPixel DIN | 18 |
| Buzzer | 17 |

Real-hardware notes: HC-SR04 ECHO is 5 V, so use a divider or level shifter. The ring and HC-SR04 need 5 V.
`diagram.json` has not been opened in Wokwi yet, so pin labels such as `GND.1` may need adjusting. Run `wokwi-cli lint`.

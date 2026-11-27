## 18. Build order (for the implementing agent)

1. Base project smoke test (section 12). **Stop if the web server doesn't load.**
2. Wiring check, one peripheral at a time: ring colours, buzzer tones, OLED text, card UID print (collect UIDs for the seed list).
3. Build the `tf-luna-sim` chip and the `lidar_uart` driver. Print distance to serial and move the slider in the simulator.
4. `state_machine` + host unit tests, then `feedback`.
5. `card_store` + `event_log`.
6. `web_api` + `web_ui`.
7. Scenarios and `pytest` for A1-A11, then fix.
8. Update README with run instructions and the known limitations (UID auth, plain HTTP, flash reset in Wokwi).

**Rules for the agent:** keep to the interfaces in section 13. Don't invent Wokwi APIs. Read the linked docs when marked unverified. If a documented Wokwi feature doesn't work, say so in the README and use the fallback listed rather than silently dropping the feature. Do not commit `.pio/`, `.wokwi/`, `*.wasm`.

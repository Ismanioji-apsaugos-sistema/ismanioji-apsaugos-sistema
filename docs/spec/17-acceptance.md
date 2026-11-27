## 17. Acceptance criteria (definition of done)

Each item is an automated check (`wokwi-cli` scenario or `pytest`), unless noted.

| # | Check |
|---|---|
| A1 | Boot with DISARMED, green ring, OLED shows IP. Web page loads at `localhost:8180`. |
| A2 | Valid card tap in DISARMED goes to EXIT_DELAY, then ARMED after `exit_delay_s`. Baseline within 2 cm of the lidar `distance`. |
| A3 | Tap during EXIT_DELAY cancels it back to DISARMED. |
| A4 | Lidar `distance` changed by more than the trip rule for 3 samples while ARMED leads to ENTRY_DELAY, then ALARM after 5 s. A single noisy sample does not trip. |
| A5 | Valid tap during ENTRY_DELAY or ALARM returns to DISARMED and silences the buzzer. |
| A6 | Unknown card is rejected: logs `card_denied` and does not change state. |
| A7 | `POST /api/arm` without a token works. `POST /api/disarm` without a token returns 401, and with a token works, also from ALARM. |
| A8 | 5 wrong PINs return 423 for 30 s and log `pin_lockout`. |
| A9 | Learn mode: add a card via the API, tap it, and it is accepted afterward. It is still accepted after a soft reboot. |
| A10 | Log has the right events in order for A2-A9, caps at 500 entries and keeps newest. |
| A11 | `fault=1` on the chip: arming is refused, `sensor_fault` is logged, and an armed system goes to ENTRY_DELAY. |
| A12 | Manual (screenshot): ring colours and OLED text per section 5. |
| A13 | `nix develop` then `pio run` builds with no warnings treated as errors. |

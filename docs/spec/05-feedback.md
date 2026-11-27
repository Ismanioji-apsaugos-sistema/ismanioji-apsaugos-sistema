## 5. Feedback (light, sound, display)

| State | NeoPixel ring | Buzzer | OLED |
|---|---|---|---|
| DISARMED | solid green, dim | silent | `DISARMED`, IP, distance |
| EXIT_DELAY | amber, ring fills as a progress bar | 1 beep/s, then 2/s in the last 5 s, then one long beep at ARMED | `ARMING 17s` |
| ARMED | slow red "breathing" | silent | `ARMED`, distance, baseline |
| ENTRY_DELAY | amber fast flash | rapid beeps (4/s) | `ENTER CODE 4s` |
| ALARM | red/blue alternating halves at 5 Hz | siren sweep 800-1600 Hz, 1 s period | `!! ALARM !!`, trigger distance |
| Card accepted | brief white flash | one high beep | `OK <name or UID tail>` |
| Card rejected | brief red flash x2 | two low beeps | `UNKNOWN CARD` |

All colours are **[default]**.

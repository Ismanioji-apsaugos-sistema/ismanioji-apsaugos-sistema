## 4. Behaviour parameters

All values are stored in NVS and editable from the web UI **[default]** unless noted.

| Parameter | Default | Source |
|---|---|---|
| Exit delay | 20 s | **[default]**, you didn't specify. Short enough for a demo, with a tight range of 5-120 s. |
| Entry delay | 5 s | you |
| Alarm duration | until disarmed | you |
| Sample rate (range) | 20 Hz | **[default]** |
| Baseline | median of 20 samples captured when EXIT_DELAY ends | **[default]** |
| Trip rule | `|d - baseline| > max(20 cm, 15 % of baseline)` for 3 consecutive samples | **[default]**. Invalid/timeout readings (no echo) are ignored. |
| Sensor range handled | 2-400 cm | HC-SR04 limits |
| PIN | 4-6 digits, default `1234` | you asked for a PIN. Default is **[default]**. |
| PIN brute-force limit | 5 wrong attempts then 30 s lockout | **[default]** |

Baseline drift: none. If the room changes, re-arm to re-baseline.

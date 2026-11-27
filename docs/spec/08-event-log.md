## 8. Event log

- Format: JSON Lines in `/log.jsonl` (LittleFS). Fields: `seq`, `t` (ms since boot, plus Unix time if NTP succeeded), `type`, `source` (`card`, `web`, `sensor`, `system`), `detail`.
- Event types: `boot`, `arm_start`, `armed`, `disarmed`, `entry_delay`, `alarm`, `card_ok`, `card_denied`, `card_added`, `card_removed`, `pin_fail`, `pin_lockout`, `config_changed`, `sensor_fault`.
- Capacity: **500 entries** **[default]**, as a ring. When over the limit, the oldest 100 are dropped in one rewrite to limit flash wear.
- Persistence: survives reboots and firmware resets in the simulator. **Caveat:** Wokwi starts from a fresh flash each time you restart the simulation, so the log is erased then. Say so in the demo. Real hardware would keep it.
- Time: Wokwi has no RTC. NTP over the gateway is attempted, and the log falls back to uptime-relative stamps.

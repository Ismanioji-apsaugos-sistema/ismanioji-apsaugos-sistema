## 10. Testing

- `wokwi-cli` scenarios (YAML) drive the simulation headless: `set-control` on `rfid1` to select and tap a card, and on `range1` to set the distance, then `wait-serial` on log lines.
- Planned scenarios: arm by card then ARMED; trip then entry delay then ALARM; trip then card disarm in time; unknown card; web arm then PIN disarm; wrong PIN lockout; log survives soft reboot.
- Python REST tests (`pytest` in the flake shell) hit `localhost:8180`. The full list is in section 17.

# NFC Security System: Wokwi Simulation Spec (v0.1)

University demo. Simulated in Wokwi (VS Code extension), built with PlatformIO + Arduino framework on an ESP32-S3.
Items marked **[default]** were chosen by the author, not by you. Change any of them before firmware is written.

## 1. Goals / non-goals

**Goals**
- Arm and disarm with an NFC card, or via a web UI.
- Exit countdown before arming; entry delay before the alarm sounds.
- Range sensor (LiDAR stand-in) detects intrusion while armed.
- OLED, light ring and buzzer give feedback. Web UI shows live status and a persistent event log.
- Everything is testable headless with `wokwi-cli` scenarios.

**Non-goals**: production security (plain HTTP, no TLS), multi-user accounts, cloud connectivity.

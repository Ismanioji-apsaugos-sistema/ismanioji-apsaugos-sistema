## 9. Firmware architecture

- Arduino framework, C++17, module per concern: `StateMachine`, `RangeSensor` (interface) with `Hcsr04Sensor`, `NfcReader`, `CardStore`, `EventLog`, `Feedback` (ring, buzzer, OLED), `WebApi`, `Config`.
- FreeRTOS tasks: sensing + NFC polling on core 1 (20 Hz); web server (async) on core 0; the state machine is single-threaded and fed by an event queue, so there are no shared-state races.
- The web layer is isolated behind `WebApi` so it can be swapped for a serial-bridge host process if the gateway can't serve HTTP on your license (see section 11).

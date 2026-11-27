## 13. Repository layout

```
alarm/
  flake.nix  platformio.ini  wokwi.toml  diagram.json  SPEC.md
  src/
    main.cpp            setup/loop, task creation, wiring of modules
    config.h            pins, defaults, seed card UIDs (section 15)
    state_machine.{h,cpp}   pure logic, no Arduino calls (unit-testable)
    range_sensor.h          interface (below)
    lidar_uart.{h,cpp}      TF-Luna-style UART driver
    hcsr04.{h,cpp}          fallback driver
    nfc_reader.{h,cpp}      MFRC522 polling, UID debounce
    card_store.{h,cpp}      LittleFS binary allow-list + seed
    event_log.{h,cpp}       JSONL ring log + serial echo
    feedback.{h,cpp}        ring, buzzer, OLED (non-blocking, driven by state)
    web_api.{h,cpp}         ESPAsyncWebServer routes, token auth, SSE
    web_ui.h                HTML/JS/CSS as a raw string literal
  chips/
    tf-luna-sim.chip.c  tf-luna-sim.chip.json  (+ built .wasm, git-ignored)
  test/
    scenarios/*.test.yaml   wokwi-cli scenarios
    api/test_api.py         pytest against localhost:8180
```

**Interfaces (fixed, so modules can be written independently):**

```cpp
struct RangeSample { uint16_t cm; uint16_t strength; bool valid; uint32_t ms; };
class RangeSensor { public: virtual bool begin()=0; virtual bool poll(RangeSample&)=0; virtual ~RangeSensor(){} };

enum class State { Disarmed, ExitDelay, Armed, EntryDelay, Alarm };
enum class Src   { Card, Web, Sensor, System };
struct Input { enum Kind { Arm, Disarm, Tick, Range, Learn } kind; Src src; uint32_t now_ms; RangeSample r; };
struct Effect { enum Kind { SetState, Log, Beep, StartLearn } kind; /* payload fields */ };
// StateMachine::handle(const Input&, std::vector<Effect>& out): pure function of (state, inputs, config)
```

The state machine **never** calls hardware. `main.cpp` turns `Effect`s into log lines, beeps and light changes. This lets the agent run unit tests on the host (`pio test -e native`).

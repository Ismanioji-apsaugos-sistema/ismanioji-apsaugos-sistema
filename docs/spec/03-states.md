## 3. System states

```
            card / web arm                 timer (exit_delay)
 DISARMED ──────────────────► EXIT_DELAY ───────────────────► ARMED
    ▲  ▲                         │ card / web disarm            │ range trip
    │  └─────────────────────────┘                              ▼
    │            card / web disarm                          ENTRY_DELAY
    ├──────────────────────────────────────────────────────────┤
    │                                                          │ timer (entry_delay) expires
    │            card / web (PIN) disarm                       ▼
    └───────────────────────────────────────────────────── ALARM  (no auto-silence)
```

| State | Entry condition | Exit |
|---|---|---|
| DISARMED | boot, or valid disarm | valid arm command, which moves to EXIT_DELAY |
| EXIT_DELAY | arm command | timer expires, which moves to ARMED. Disarm cancels it and returns to DISARMED. |
| ARMED | exit delay finished; baseline captured | range trip, which moves to ENTRY_DELAY. Disarm returns to DISARMED. |
| ENTRY_DELAY | trip while ARMED | disarm returns to DISARMED. Timer expiry moves to ALARM. |
| ALARM | entry delay expired | disarm only (authorised card or web PIN). **No auto-silence.** |

Arm commands are accepted only in DISARMED. A card tap toggles: DISARMED arms, and any other state disarms.
Any state change is written to the log.

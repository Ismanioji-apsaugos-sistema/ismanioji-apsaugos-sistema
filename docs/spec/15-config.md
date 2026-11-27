## 15. Config constants (`config.h`)

```
EXIT_DELAY_S=20  ENTRY_DELAY_S=5  TRIP_MIN_CM=20  TRIP_PCT=15  TRIP_SAMPLES=3
BASELINE_SAMPLES=20  SAMPLE_HZ=20  LEARN_MODE_S=15  MAX_CARDS=256  MAX_LOG=500
PIN_DEFAULT="1234"  PIN_MAX_FAILS=5  PIN_LOCKOUT_S=30  TOKEN_TTL_S=300
WIFI_SSID="Wokwi-GUEST"  WIFI_CHANNEL=6
```

**Seed card UIDs:** Wokwi's MFRC522 offers a fixed set of cards (blue/yellow/red cards, an NFC tag, a key fob), and their UIDs aren't documented. Step 2 of the build order prints each card's UID to serial. Then put two of them in `SEED_CARDS` (label "Alice", "Bob") and leave the rest unknown.

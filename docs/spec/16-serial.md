## 16. Serial protocol for tests

Every state change, NFC read and log entry is echoed on `Serial` (115200) as one line, so `wait-serial` can assert on it:

```
[BOOT] alarm v0.1 ip=10.13.37.2
[STATE] DISARMED->EXIT_DELAY src=card
[STATE] EXIT_DELAY->ARMED src=system baseline=200
[STATE] ARMED->ENTRY_DELAY src=sensor d=140
[STATE] ENTRY_DELAY->ALARM src=system
[STATE] ALARM->DISARMED src=web
[NFC] uid=04A1B2C3 result=ok|denied
[LOG] seq=12 t=34567 type=armed src=system detail=baseline=200
```

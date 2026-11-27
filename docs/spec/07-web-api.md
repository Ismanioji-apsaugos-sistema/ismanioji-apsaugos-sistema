## 7. Web UI and API (authoritative contract)

Served by the ESP32 on port 80. Wokwi forwards `http://localhost:8180` to it (`wokwi.toml`). The page is embedded in firmware (PROGMEM), so no filesystem image is needed. Live updates use Server-Sent Events (`/events`), with 1 s polling of `/api/status` as fallback.

**Auth:** `POST /api/login {"pin":"1234"}` returns `{"token":"<32 hex>","expires_s":300}`. Protected endpoints need header `X-Token`. Tokens live in RAM (max 4, oldest evicted). 5 wrong PINs trigger a 30 s lockout.
**Errors:** always `{"error":"<code>","message":"<text>"}` with HTTP 400 bad input, 401 missing/invalid token or wrong PIN, 409 not allowed in current state, 423 locked out.

| Endpoint | Auth | Request, then response |
|---|---|---|
| `GET /` | none | HTML single-page UI: status, big ARM/DISARM button, log table, card list, settings |
| `GET /api/status` | none | `{"state":"disarmed\|exit_delay\|armed\|entry_delay\|alarm","remaining_ms":0,"distance_cm":200,"baseline_cm":200,"uptime_ms":123456,"ip":"10.13.37.2","learn_mode":false,"sensor_ok":true,"cards":2}` |
| `GET /events` | none | SSE; event `status` (same JSON as above) and event `log` (one log entry) |
| `POST /api/arm` | none | `{}` returns status. 409 unless DISARMED. |
| `POST /api/login` | none | see above |
| `POST /api/disarm` | token | `{}` returns status. Valid in EXIT_DELAY, ARMED, ENTRY_DELAY, ALARM. 409 if DISARMED. |
| `GET /api/log?limit=50&before=<seq>` | none | `{"entries":[<log entry>...],"total":123}`, newest first |
| `POST /api/log/clear` | token | `{}` returns `{"total":0}` |
| `GET /api/cards` | token | `{"cards":[{"uid":"04A1B2C3","label":"Alice"}]}` |
| `POST /api/cards/learn` | token | `{"label":"Bob"}` starts 15 s learn mode |
| `DELETE /api/cards/{uid}` | token | returns `{"cards":n}` |
| `GET/POST /api/config` | token | `{"exit_delay_s":20,"entry_delay_s":5,"trip_min_cm":20,"trip_pct":15,"trip_samples":3,"new_pin":"..."}` (`new_pin` write-only) |

- PIN travels over plain HTTP, which is acceptable in a simulation. Call it out in the report. PIN is stored as salted SHA-256 in NVS **[default]**.
- Status and log are readable without auth **[default]**. Tell me if the log should need a token.

# API smoke commands (docs/spec/07-web-api.md)

Headless `wokwi-cli` can't reach a running sim on this plan, so these were
never actually run here -- they're the commands for `docs/manual-tests/
T06-web-api.md`'s numbered steps. Port 80 -> `localhost:8180` via wokwi.toml.

```sh
curl -s http://localhost:8180/api/status
curl -s -X POST http://localhost:8180/api/arm
curl -s -X POST http://localhost:8180/api/login \
     -H 'Content-Type: application/json' -d '{"pin":"1234"}'
TOKEN=<paste token from the login response>
curl -s -X POST http://localhost:8180/api/disarm -H "X-Token: $TOKEN"
curl -s "http://localhost:8180/api/log?limit=5"
curl -s "http://localhost:8180/api/log?limit=500"   # clamps to 100 entries server-side
curl -s -X POST http://localhost:8180/api/log/clear -H "X-Token: $TOKEN"
curl -s http://localhost:8180/api/cards -H "X-Token: $TOKEN"
curl -s -X POST http://localhost:8180/api/cards/learn -H "X-Token: $TOKEN" \
     -H 'Content-Type: application/json' -d '{"label":"Guest"}'
curl -s -X POST http://localhost:8180/api/cards/learn -H "X-Token: $TOKEN" \
     -H 'Content-Type: application/json' -d '{"label":"<script>x</script>"}'  # expect 400
curl -s -X DELETE http://localhost:8180/api/cards/01020304 -H "X-Token: $TOKEN"
curl -s http://localhost:8180/api/config -H "X-Token: $TOKEN"
curl -s -X POST http://localhost:8180/api/config -H "X-Token: $TOKEN" \
     -H 'Content-Type: application/json' -d '{"exit_delay_s":30}'
curl -s -N http://localhost:8180/events   # Ctrl-C after a couple of lines
for i in 1 2 3 4 5; do curl -s -X POST http://localhost:8180/api/login \
  -H 'Content-Type: application/json' -d '{"pin":"0000"}'; echo; done   # 5th -> 423
```

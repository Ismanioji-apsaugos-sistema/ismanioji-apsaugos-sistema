# Acceptance mapping (spec 17)

| A# | Covered by |
|---|---|
| A1 | `scenarios/*.test.yaml` (`[BOOT]` line) + `docs/manual-tests/T07-web-ui.md` step 1 (page load) |
| A2 | `scenarios/arm-disarm.test.yaml`, `scenarios/intrusion.test.yaml` |
| A3 | `scenarios/arm-disarm.test.yaml` |
| A4 | `scenarios/intrusion.test.yaml` |
| A5 | `scenarios/intrusion.test.yaml` (both ENTRY_DELAY and ALARM runs) |
| A6 | `scenarios/unknown-card.test.yaml` |
| A7 | `api/test_api.py::test_arm_without_token_then_rearm_refused`, `::test_disarm_requires_token` |
| A8 | `api/test_api.py::test_login_lockout` |
| A9 | `api/test_api.py::test_cards_learn_flow` (REST half only) + `docs/manual-tests/T08-scenarios.md` (tap + reboot, manual — simulator-only controls) |
| A10 | `api/test_api.py::test_log_cap_keeps_newest` |
| A11 | `scenarios/sensor-fault.test.yaml` |
| A12 | manual, not automatable (visual ring/OLED check) |
| A13 | `pio run` (no test file, `scripts/run-tests.sh`'s build step) |

`scenarios/persist.test.yaml` (T05) is the boot-seeding/log-echo half of A9/A10, kept as-is.

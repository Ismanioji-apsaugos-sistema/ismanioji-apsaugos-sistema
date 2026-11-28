#!/usr/bin/env bash
# One-line PASS/FAIL per check, <30 lines of output, non-zero exit on any
# failure. Scenario/API checks need wokwi-cli's Simulation API (a CI token)
# and a running sim respectively -- both unavailable on this project's free
# plan (see "Environment constraints" in PROGRESS.md), so on this plan every
# scenario/pytest line below reports FAIL (Unauthorized / connection
# refused). That is expected here; this script is the driver for a future
# paid run or CI box that does have a token and a sim.
set -uo pipefail
cd "$(dirname "$0")/.."

fail=0

if pio run >/tmp/run-tests-build.log 2>&1; then
    echo "PASS build"
else
    echo "FAIL build (see /tmp/run-tests-build.log)"
    grep -m3 -iE "error" /tmp/run-tests-build.log
    exit 1
fi

for f in test/scenarios/*.test.yaml; do
    name="$(basename "$f" .test.yaml)"
    if wokwi-cli . --timeout 20000 --scenario "$f" >/tmp/run-tests-"$name".log 2>&1; then
        echo "PASS scenario/$name"
    else
        echo "FAIL scenario/$name ($(tail -1 /tmp/run-tests-"$name".log))"
        fail=1
    fi
done

if pytest -q test/api/test_api.py >/tmp/run-tests-pytest.log 2>&1; then
    echo "PASS pytest"
else
    echo "FAIL pytest ($(tail -1 /tmp/run-tests-pytest.log))"
    fail=1
fi

exit "$fail"

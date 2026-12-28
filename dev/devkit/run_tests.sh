#!/bin/bash
# Runs every page test against the fake box.  usage: run_tests.sh <repo dir> <webpage.h>
# Screenshots go to $OUT (default /tmp/espobd-shots). Needs Playwright (preinstalled in the workspace).
set -u
KIT=$(cd "$(dirname "$0")" && pwd); REPO=$1; WEBH=$2
export OUT=${OUT:-/tmp/espobd-shots}; mkdir -p "$OUT"
python3 "$KIT/extract_wifi.py" "$WEBH" "$OUT/wifi.html"; export WIFI_HTML=$OUT/wifi.html
(cd "$REPO" && python3 -m http.server 8765 >/dev/null 2>&1 &) ; sleep 1
export NODE_PATH=$(npm root -g)
fail=0
for t in e2e files strip gauges themes tc layout fuel upshift trip volts pids slip tires wheels wifipage; do
  echo "== $t"; timeout 300 node "$KIT/$t.js" 2>&1 | grep -v '^PASS' ; [ ${PIPESTATUS[0]} -eq 0 ] || fail=1
done
pkill -f "http.server 8765" 2>/dev/null
[ $fail -eq 0 ] && echo "ALL TESTS PASSED" || echo "SOME TESTS FAILED"
exit $fail

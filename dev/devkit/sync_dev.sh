#!/bin/bash
# Copies the current firmware + dev kit into the page repo's dev/ folder (public!), with the hotspot
# password and Bluetooth PIN replaced by placeholders. Commit and push it together with page changes.
#   usage: sync_dev.sh <repo dir> <sketch dir with ESP-OBD_vN.ino + webpage.h> <devkit dir>
set -e
REPO=$1; SK=$2; KIT=$3
INO=$(ls "$SK"/ESP-OBD_v*.ino | head -1)
D="$REPO/dev"; mkdir -p "$D/firmware/ESP-OBD" "$D/devkit" "$D/docs"
sed -E 's|^#define AP_PASS .*|#define AP_PASS   "your-password"  // WPA2, 8+ characters: set your own (public copy)|;
        s|^#define BLE_PIN .*|#define BLE_PIN   000000           // 6-digit Bluetooth pairing PIN: set your own (public copy)|' \
  "$INO" > "$D/firmware/ESP-OBD/ESP-OBD.ino"
grep -q 'your-password' "$D/firmware/ESP-OBD/ESP-OBD.ino" && grep -q 'BLE_PIN   000000' "$D/firmware/ESP-OBD/ESP-OBD.ino" \
  || { echo "REDACTION FAILED, not syncing"; rm -f "$D/firmware/ESP-OBD/ESP-OBD.ino"; exit 1; }
cp "$SK/webpage.h" "$D/firmware/ESP-OBD/"
# Version file: a change to it on main publishes GitHub Release v<number> (.github/workflows/release.yml).
V=$(sed -nE 's/^#define FW_VERSION "[^"]* v([0-9]+)".*/\1/p' "$INO")
[ -n "$V" ] && echo "$V" > "$D/firmware/version.txt" || echo "WARNING: no vN in FW_VERSION, version.txt not updated"
cp "$KIT/HANDOFF.md" "$D/HANDOFF.md"; cp "$KIT/README_dev.md" "$D/README.md"
for f in setup_build.sh build.sh esp32_index_3.3.12.json run_tests.sh e2e.js files.js strip.js gauges.js themes.js tc.js layout.js wifipage.js \
         fakebox.js build_preview.py extract_wifi.py recparse.py stripflicker.py fuel.js upshift.js trip.js volts.js pids.js slip.js tires.js wheels.js tirereplay.py sync_dev.sh README_dev.md; do cp "$KIT/$f" "$D/devkit/"; done
# Docs. The log-analysis chat keeps fiesta-hs-can-signals.md current (project doc fiesta-hs-can-signals.md)
# and pushes it to dev/docs/ itself. Refresh $KIT/docs/fiesta-hs-can-signals.md from that project doc BEFORE
# running this. Never copy an older one over it: if the repo copy differs, it's skipped (FORCE_DOCS=1 only when
# you've checked the project doc is newer than the repo copy).
for f in "$KIT"/docs/*.md; do
  b=$(basename "$f"); t="$D/docs/$b"
  if [ "$b" = fiesta-hs-can-signals.md ] && [ -f "$t" ] && ! cmp -s "$f" "$t" && [ -z "${FORCE_DOCS:-}" ]; then
    echo "SKIPPED docs/$b: the repo copy differs. Refresh it from the project doc fiesta-hs-can-signals.md first."
    continue
  fi
  cp "$f" "$D/docs/"
done
touch "$REPO/.nojekyll"
echo "dev/ synced from $(basename "$INO")"

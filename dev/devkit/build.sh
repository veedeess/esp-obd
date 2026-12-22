#!/bin/bash
# Compile a sketch folder (ESP-OBD_vN/ with ESP-OBD_vN.ino + webpage.h) to an OTA .bin.
#   usage: build.sh <sketch dir> <out dir>      -> <out dir>/<name>.ino.bin  (flash over OTA)
set -e
BASE=${BASE:-$PWD}   # folder holding bin/arduino-cli and arduino-cli.yaml (run from there or set BASE)
"$BASE/bin/arduino-cli" --config-file "$BASE/arduino-cli.yaml" compile \
  --fqbn esp32:esp32:XIAO_ESP32C3:PartitionScheme=min_spiffs \
  --build-property runtime.tools.ctags.path="$BASE/actags" \
  --warnings default --output-dir "$2" "$1" > "$2.log" 2>&1 || { tail -40 "$2.log"; exit 1; }
# compiler warnings in the sketch itself (libraries left out): read them, one was a real buffer overflow (v38)
grep -E "ESP-OBD[^/]*\.ino:[0-9]+:[0-9]+: (warning|error)" "$2.log" | grep -v "NimBLEService::start" | sort -u || true
grep -E "Sketch uses|Global var" "$2.log" || true
ls -la "$2"/*.ino.bin

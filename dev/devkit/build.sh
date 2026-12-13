#!/bin/bash
# Compile a sketch folder (ESP-OBD_vN/ with ESP-OBD_vN.ino + webpage.h) to an OTA .bin.
#   usage: build.sh <sketch dir> <out dir>      -> <out dir>/<name>.ino.bin  (flash over OTA)
set -e
BASE=${BASE:-$PWD}   # folder holding bin/arduino-cli and arduino-cli.yaml (run from there or set BASE)
"$BASE/bin/arduino-cli" --config-file "$BASE/arduino-cli.yaml" compile \
  --fqbn esp32:esp32:XIAO_ESP32C3:PartitionScheme=min_spiffs \
  --build-property runtime.tools.ctags.path="$BASE/actags" \
  --output-dir "$2" "$1" 2>&1 | grep -iv "initializing instance" | grep -iE " error|warning:|Sketch uses|Global var" || true
ls -la "$2"/*.ino.bin

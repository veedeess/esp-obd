#!/bin/bash
# One-time build setup for ESP-OBD in a fresh Claude workspace (only GitHub is reachable, not
# downloads.arduino.cc, so everything comes from GitHub releases). Takes a few minutes.
#   arduino-cli 1.1.1, ESP32 core 3.3.12 (C3 only), NimBLE-Arduino 2.6.0, Adafruit NeoPixel 1.15.5,
#   and Arduino's ctags built from source (arduino-cli can't download it here).
# Then build with build.sh.  Override install dirs with BASE (default /home/claude).
set -e
BASE=${BASE:-/home/claude}
mkdir -p "$BASE/bin" "$BASE/.arduino-data" "$BASE/Arduino/libraries"
cd "$BASE"
if [ ! -x bin/arduino-cli ]; then
  curl -sSL -o acli.tgz https://github.com/arduino/arduino-cli/releases/download/v1.1.1/arduino-cli_1.1.1_Linux_64bit.tar.gz
  tar -xzf acli.tgz -C bin arduino-cli && rm acli.tgz
fi
if [ ! -x actags/ctags ]; then
  rm -rf actags && git clone -q https://github.com/arduino/ctags.git actags
  (cd actags && autoheader 2>/dev/null && autoconf 2>/dev/null && ./configure >/dev/null && make -j4 >/dev/null)   # needs autoconf, gcc, make
fi
KIT=$(cd "$(dirname "$0")" && pwd)
cp "$KIT/esp32_index_3.3.12.json" "$BASE/esp32_index.json"
cat > "$BASE/arduino-cli.yaml" <<YAML
board_manager:
  additional_urls:
    - file://$BASE/esp32_index.json
directories:
  data: $BASE/.arduino-data
  user: $BASE/Arduino
YAML
A="bin/arduino-cli --config-file $BASE/arduino-cli.yaml"
$A core update-index 2>&1 | grep -v "downloads.arduino.cc" || true
$A core install esp32:esp32@3.3.12
[ -d Arduino/libraries/NimBLE-Arduino ] || git clone -q --depth 1 --branch 2.6.0 https://github.com/h2zero/NimBLE-Arduino.git Arduino/libraries/NimBLE-Arduino
[ -d Arduino/libraries/Adafruit_NeoPixel ] || git clone -q --depth 1 --branch 1.15.5 https://github.com/adafruit/Adafruit_NeoPixel.git Arduino/libraries/Adafruit_NeoPixel
echo "Build setup done."

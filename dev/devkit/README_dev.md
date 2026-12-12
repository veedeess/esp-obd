# ESP-OBD developer folder

Backup of everything needed to keep developing ESP-OBD (Fiesta OBD box + this phone page). The live page is
`index.html` at the top of this repo; nothing here is used by it.

- `HANDOFF.md` — start here: current versions, workflow, build setup, architecture, protocol, decisions.
- `firmware/ESP-OBD/` — latest firmware (open `ESP-OBD.ino` in the Arduino IDE; `webpage.h` sits next to it).
  The hotspot password and Bluetooth PIN are placeholders in this public copy: set your own before building.
- `devkit/` — build setup (`setup_build.sh`, `build.sh`), fake box + page tests (`run_tests.sh`), preview
  builder, `.rec` recording parser, and `sync_dev.sh` (refreshes this folder).
- `docs/` — Fiesta HS-CAN signal map, future C5 carrier board and production PCB notes.

## Building the firmware locally
- Arduino IDE: open `firmware/ESP-OBD/ESP-OBD.ino` (`webpage.h` must sit next to it). Set `AP_PASS` (8+ characters)
  and `BLE_PIN` (6 digits) near the top first: the repo copy has placeholders.
- Board package "esp32 by Espressif" 3.3.12, board XIAO_ESP32C3, Partition Scheme "Minimal SPIFFS".
- Libraries (Library Manager): NimBLE-Arduino by h2zero 2.6.0, Adafruit NeoPixel by Adafruit 1.15.5.
- Sketch > Export Compiled Binary gives the `.bin` for the box's Firmware update page.
- Command line / cloud workspace: `devkit/setup_build.sh`, then `devkit/build.sh <sketch dir> <out dir>`.

## How to publish a new firmware version
Releases are automatic (`.github/workflows/release.yml`). Each release gets the OTA `.bin` (built by GitHub Actions
with placeholder secrets) and `README.txt` from `firmware/RELEASE_README.txt`.

1. Bump `FW_VERSION` in the firmware to the next `vN` and run `devkit/sync_dev.sh`. It writes the number to
   `firmware/version.txt`.
2. Commit and push to main. A changed `firmware/version.txt` builds and publishes release `vN`. Commits that
   don't touch it never release.

Other ways: push a tag like `v35`, or Actions > Release firmware > Run workflow with a version (leave it blank
for a test build that only uploads the `.bin` as a run artifact). If a commit changes `version.txt` without
meaning to release, put `[skip ci]` in the commit message. Never commit `.bin` files (they're in `.gitignore`).

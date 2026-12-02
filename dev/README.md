# ESP-OBD developer folder

Backup of everything needed to keep developing ESP-OBD (Fiesta OBD box + this phone page). The live page is
`index.html` at the top of this repo; nothing here is used by it.

- `HANDOFF.md` — start here: current versions, workflow, build setup, architecture, protocol, decisions.
- `firmware/ESP-OBD/` — latest firmware (open `ESP-OBD.ino` in the Arduino IDE; `webpage.h` sits next to it).
  The hotspot password and Bluetooth PIN are placeholders in this public copy: set your own before building.
- `devkit/` — build setup (`setup_build.sh`, `build.sh`), fake box + page tests (`run_tests.sh`), preview
  builder, `.rec` recording parser, and `sync_dev.sh` (refreshes this folder).
- `docs/` — Fiesta HS-CAN signal map, future C5 carrier board and production PCB notes.

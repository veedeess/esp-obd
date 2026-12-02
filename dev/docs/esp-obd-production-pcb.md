# ESP-OBD production PCB concept (hypothetical, Nov 2026)

Full doc with block diagram and BOM: https://claude.ai/artifact/APQhMQs9eVJyjPVtRCTakW

## Key picks
- MCU: ESP32-C5-WROOM-1-N8R8 (2 native TWAI/CAN FD controllers, WiFi 6, BLE, PSRAM). The ESP32-S31 is the v2 candidate once its software support matures.
- CAN: 2x TI TCAN1043A-Q1 (silent mode at power-up, INH wake drives the 5 V buck enable, VIO 3.3 V), ESD2CAN24-Q1, split termination on a jumper that is open by default
- IMU: ST ASM330LHHX (automotive, same family as LSM6DS3)
- GPS: u-blox MAX-M10S + u.FL active antenna + supercap backup
- SD: Hirose DM3AT push-push microSD, SPI mode, load switch for card resets
- Power: fuse -> LM74700-Q1 ideal diode -> SMCJ24A TVS -> TPS54360B-Q1 5 V/3.5 A -> TPS62A02 3.3 V; TPS2116 mux for USB-C bench power
- LED out: SN74AHCT1G125 level shift, TPS22965 load switch, PTC, 1000 uF at the connector
- 12 V sense divider to the ADC; Molex Micro-Fit connectors (6-pin OBD, 3-pin LED); Qwiic expansion

## Sleep/wake
Bus traffic wakes a transceiver -> INH turns on the buck -> ESP boots with both buses silent. Bus goes quiet for 30-60 s -> close the log, strip off, transceivers to sleep -> board fully off (target <100 uA).

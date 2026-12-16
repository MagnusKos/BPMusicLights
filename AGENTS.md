# AGENTS.md

Working notes for anyone (or anything) touching this repo.

## Environment

Board on /dev/ttyUSB0, an ESP-WROOM-32 dev board, chip ESP32-D0WDQ6
silicon revision v1.0, verified with esptool chip-id. 4MB flash, no
PSRAM, classic BT. Linux host.

## Hardware facts, already checked, don't re-verify

- Classic BT present, A2DP sink is the transport. No custom phone app,
  no LE Audio, no BLE.
- ESP32-S3 is rejected for this build (BLE only, no A2DP).
- 50 WS2811 pixels, 5V string, one addressable pixel per bulb.
- Data pin: one of GPIO 16/17/18/25/26/27, through a 330-470R series
  resistor. ESP32 GND tied to PSU GND. PSU is external 5V 3A.
- The chip is silicon rev v1.0 and that is fine for this stack. The old
  NuttX deprecation story is irrelevant here, we do not use NuttX.

## Plan of record

Arduino framework, ESP32-A2DP (pschatzmann) for audio reception, beat
detection on the PCM stream, RMT for pixel output. Nothing of this is
built yet.

## Rules

Do not run git. The owner stages and commits himself. Write files and
report what changed. Do not add "for later" code or scaffolding nobody
asked for.

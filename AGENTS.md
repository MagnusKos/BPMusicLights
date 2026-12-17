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
- String bench-verified: RGB color order, decodes both 400 and 800 kHz
  (400 is the default, kept for timing margin). Re-check with diag/'k'
  only if the wiring changes.
- Bench result: ~1.2 V drop along the string, no visible effect, owner
  accepted it. If tail pixels glitch at bright peaks later, the fix is
  tail-end power injection, not firmware.
- Brightness invariant: dim() runs AFTER gammaCorrect in setPixel.
  Dimming in the HSV value domain collapses the low range to black and
  rounds dim warm colors to pure red. Do not move it back.
- The chip is silicon rev v1.0 and that is fine for this stack. The old
  NuttX deprecation story is irrelevant here, we do not use NuttX.

## Plan of record

Arduino framework, ESP32-A2DP (pschatzmann) for audio reception, beat
detection on the PCM stream, RMT for pixel output.

Stages:
1. Bench bring-up, no BT: patterns, tuning tools, color policy. DONE,
   flashed, serial CLI answered on the live board.
2. A2DP sink, PCM frames in. NOT STARTED.
3. Beat detection driving the patterns. NOT STARTED.

## Toolchain

PlatformIO Core 6.2.0, user-local install, binary at
~/.platformio/penv/bin/pio (add to PATH). Versions pinned in
platformio.ini after a verified build: espressif32@9.0.0, Arduino
framework 4.4.0, Adafruit NeoPixel@1.16.0. First build downloads the
toolchain and takes ~12 minutes; rebuilds are seconds.

Host-side color checks, no framework:
    g++ -std=c++17 -Wall -Wextra -Isrc src/colors.cpp test/test_colors.cpp -o /tmp/test_colors && /tmp/test_colors

Flash and monitor:
    pio run -t upload
    pio device monitor   (115200)

Serial control tool, stdlib python3 only:
    ./ctl.py               # interactive
    ./ctl.py p + - g o k   # one-shot

Stage 2 note: Arduino core 4.4 is recent. Before wiring in ESP32-A2DP,
check its release notes against core 4.x; if it does not build, pin this
project to an older platform version for stage 2 rather than patching
the library.

## Rules

Do not run git. The owner stages and commits himself. Write files and
report what changed. Do not add "for later" code or scaffolding nobody
asked for.

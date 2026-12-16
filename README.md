# BPMusicLights

A phone connects to this thing over Bluetooth and plays music. There is no
speaker. The device takes the audio samples from the stream, watches for
the beat, and blinks a strand of 50 RGB pixels in time with the music.

## Hardware

ESP-WROOM-32 dev board (FCC ID 2AC7Z-ESPWROOM32). The chip is an
ESP32-D0WDQ6, silicon revision v1.0, confirmed with esptool. Revision v1.0
is the ordinary mass production silicon, and it has Bluetooth Classic,
which is the whole point: the phone pairs like with a BT speaker and any
app can play to it. An ESP32-S3 was considered first and dropped, it is
BLE only and cannot receive A2DP.

Lights: 50 RGB bulbs on a 5V string. Each bulb is a 4-pin RGB LED on a
small PCB with a WS2811 driver, bulbs chained in series over 3 wires.
One bulb is one addressable pixel, so full per-bulb RGB control.

Power: external 5V PSU, 3A or better. 50 pixels at full white is about
3A. Only data and ground go to the ESP32.

## Wiring

Data from a GPIO through a 330 to 470 ohm resistor into the string input.
Usable pins: 16, 17, 18, 25, 26, 27. Stay away from strapping pins
(0, 2, 12, 15). Find the input end of the string first, there is usually
an arrow on the pixel PCBs showing the data direction.

The PSU ground and the ESP32 ground must be connected, otherwise the data
signal has no reference.

3.3V data into 5V pixels is below the datasheet threshold but works in
practice. If pixels glitch, a 74AHCT125 level shifter fixes it. Not
needed so far.

Keep the pixel wiring away from the board antenna. WS281x data lines
radiate noise into the 2.4GHz band, which is where the Bluetooth lives.

If the last bulbs dim on bright scenes, feed 5V into the far end of the
string as well.

## Software

Stage 1, the bench bring-up, is written and running: no Bluetooth, no audio,
just lights and the tuning tools. Next stages: receive audio over A2DP,
then detect the beat and drive the lights from it.

Layout:

- `platformio.ini` - build config, versions pinned after a verified build
- `src/config.h` - every tunable in one place: pin, pixel count, driver
  flags, brightness cap, the hue bands the color policy uses
- `src/colors.*` - the color pipeline (HSV to RGB, gamma, the no-violet and
  reduced-blue rules). Pure C++ with no Arduino dependencies, so the same
  code builds on the host and is covered by `test/test_colors.cpp`
- `src/main.cpp` - the strip driver, the patterns, and a serial console for
  live tuning

Build, flash, watch:

    pio run
    pio run -t upload
    pio device monitor

Control without the monitor:

    ./ctl.py                # interactive, q quits
    ./ctl.py p + + - g o k  # one-shot keys

Port defaults to /dev/ttyUSB0, override with BPML_PORT. Stdlib python3,
no extra packages needed.

Host-side checks for the color logic:

    g++ -std=c++17 -Wall -Wextra -Isrc src/colors.cpp test/test_colors.cpp -o /tmp/test_colors && /tmp/test_colors

## Tuning the strip

The sketch talks at 115200 baud. Keys: `p` next pattern, `+`/`-`
brightness, `g` gamma on/off, `o` color order, `k` 400/800 kHz, `?` help.

Start with the `diag` pattern. It lights pixel 0 red, 1 green, 2 blue,
3 white, 4 gray, all raw values. If pixel 0 is not red, the color order is
wrong: press `o` until it is. Write the working order down, that is the
fixed setting for this string.

The `ramp` pattern shows a grayscale staircase from 0 to 255 across the
string. Toggle `g` and compare: with gamma the low end looks smooth,
without it the first bulbs jump from black to bright and the steps look
uneven. That unevenness is the "some RGB values looked odd" effect: it is
missing gamma, not broken pixels. The mid-bulb gray at ~128 is another
giveaway, it should look noticeably darker than half brightness with
gamma on.

If colors flicker or land on wrong bulbs, the string is a 400 kHz variant:
press `k` and see if it settles. If nothing lights at all, check the data
wire is on the input end of the string (arrow on the pixel PCBs) and that
the resistor is in line.

The color rules live in `config.h` as hue bands: 236 to 335 degrees is
violet and purple, never shown, it jumps to dim blue or pink. 200 to 236
is blue, dimmed to about 60 percent. Christmas palette colors are chosen
inside the allowed ranges, the `cycle` pattern shows the rule in motion.

## Status

Stage 1 runs on the board. Bench tuning of the real string is pending
(wire the string, run diag and ramp, settle the color order and speed).
Then Bluetooth.

# BPMusicLights

![PlatformIO](https://shields.io/badge/Build%20with-PlatformIO-E37B0D?style=flat&logo=platformio&logoColor=white)
![FreeCAD](https://img.shields.io/badge/Modeled%20in-FreeCAD-%23418FDE.svg?style=flat&logo=freecad&logoColor=white)
[![License: MPL 2.0](https://custom-icon-badges.demolab.com/badge/License-MPL_2.0-brightgreen?style=flat&logo=law&logoColor=white)](./LICENSE)
[![ZeroVer](https://shields.io/badge/ZeroVer-v0.x-blue?style=flat&logo=semanticrelease&logoColor=white)](https://0ver.org)



<img src="./docs/assets/bp_logo.png?raw=true"
 align="right" width="200" alt="Logo by LoafLoading" />


Have you ever dreamed of a light-and-music display system? How about a set of musical fairy lights? 
And what if you were to attach those very lights to your backpack? _Oh, good grief..._

Yes, that's exactly what this project is about! Now you can delight everyone around you with lively, 
flashing lights – all by spending just a few minutes connecting some cheap components ordered from China! 
Simply pair your phone with your shiny new gadget via Bluetooth, play your favorite music, and you're all set.
And if your phone supports streaming audio to multiple devices at once, 
you could even host a full-blown rave right outside your apartment building! 
_Just watch out for any rotten tomatoes..._


## What the heck actually

_BP_ stands for _BackPack_, so the intended name is _BackPackMusicLights_.

A phone connects to this thing over Bluetooth and plays music. There is no
speaker. The device takes the audio samples from the stream, watches for
the beat, and blinks a strand of 50 RGB pixels in time with the music.

<details open>
  <summary><b>Hide this movie theatre</b></summary>
  <br>
  <table>
    <tr>
      <td align="center">
        <img src="./docs/assets/demo_static.webp" width="360">
        </img>
      </td>
      <td align="center">
        <img src="./docs/assets/demo_audio.webp" width="360">
        </img>
      </td>
    </tr>
  </table>
</details>

## Docs

Here are links to files containing documents, in case you’re interested
in reading more about the project:

- [Project's design](./docs/Design.md)
- [Lights patterns](./docs/Patterns.md)
- [Physical assembly instructions](./docs/Assembly.md)

## Basic info

### Hardware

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

### Wiring

Data from a GPIO through a 330 to 470 ohm resistor into the string input.
Usable pins: 16, 17, 18, 25, 26, 27. Stay away from strapping pins
(0, 2, 12, 15) - GPIO0 is taken by the dev board's BOOT button, which
the firmware uses as the pattern button. Find the input end of the
string first, there is usually an arrow on the pixel PCBs showing the
data direction.

The PSU ground and the ESP32 ground must be connected, otherwise the data
signal has no reference.

More hardware notes (antenna clearance, level shifting, power
injection, the bench measurements on this particular string) live in
docs/Design.md.

### Software

Build, flash, watch (if `pio` is not found in a new terminal, run
`source ~/.bashrc` or reopen the terminal, the PATH line is there):

    pio run                 # release build: the real patterns only
    pio run -t upload
    pio device monitor

The bench build adds the calibration/wiring patterns (diag, ramp,
floor, cal) and their keys; flash it when the string needs retuning:

    pio run -e esp32dev-bench -t upload

Control without the monitor:

    ./ctl.py                # interactive, q quits
    ./ctl.py p + + - g  # one-shot keys

Port defaults to /dev/ttyUSB0, override with BPML_PORT. Stdlib python3,
no extra packages needed.

Host-side checks for the color and audio logic:

    g++ -std=c++17 -Wall -Wextra -Isrc src/colors.cpp src/audio.cpp test/test_colors.cpp -o /tmp/test_colors && /tmp/test_colors

The console keys, at 115200 baud: `p` next pattern, `+`/`-` brightness,
`g` gamma, `b` bluetooth status, `y` accept pairing, `x` xmas palette,
`?` help. The bench build additionally has `o` color order, `k`
400/800 kHz and `c` calibration channel, for the tuning patterns.
Without a serial connection at all, pressing the dev board's **BOOT
button** does what `p` does - cycles the active pattern set.

### Bluetooth

The device shows up in the phone's Bluetooth settings as `BPMusicLights`
(`BT_NAME` in config.h).
Pair once, connect, play music from any app. Pairing uses numeric
comparison: the phone shows a random 6-digit code, the same code prints
on the serial console, and pairing completes when you send `y`.

With no phone connected, the classic patterns run and `p` cycles them.
Connected and playing, the audio patterns run, a separate set also
cycled with `p`. Paused music falls back to a dim amber standby. The
full pattern catalog: docs/Patterns.md. The pairing-gate rationale, the
stack internals and the debugging history: docs/Design.md.

## License

MPL-2.0 (see LICENSE). File-level copyleft: anyone distributing a
product built on this code must publish the source of every file
taken from this project, modifications included, under MPL-2.0, and
keep the copyright notices in those files intact. Their own new
files may be under any license, including closed source.

The default MPL-2.0 text also designates GPL-3 (and LGPL/AGPL) as
secondary licenses, so this code can still be incorporated into
GPL-3 projects later. Dependency licenses (all compatible, pinned
by platformio.ini): Arduino ESP32 core LGPL-2.1-or-later, Adafruit
NeoPixel LGPL-3.0, ESP32-A2DP and the Espressif IDF precompiled
libraries Apache-2.0, the Espressif binary blobs (libbt, libphy,
...) under Espressif's redistribution notice. Note for closed
derivatives: the LGPL libraries still require user-relinkable
object files and their sources.

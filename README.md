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

If amber or warm colors read as cold white, the string's green/blue
dies are hotter than its red one (typical for discrete-RGB bullets).
Calibrate per channel with the `c` and `+`/`-` keys, see PATTERNS.md;
bake the values into `CAL_R`/`CAL_G`/`CAL_B` in config.h when done.

If the last bulbs dim on bright scenes, feed 5V into the far end of the
string as well.

## Software

Stage 1, the bench bring-up, is written and running: no Bluetooth, no audio,
just lights and the tuning tools. Next stages: receive audio over A2DP,
then detect the beat and drive the lights from it.

Layout:

- `platformio.ini` - build config, versions pinned after a verified build.
  ESP32-A2DP is pinned by git tag because the library is not in this
  PlatformIO registry mirror
- `src/config.h` - every tunable in one place: pin, pixel count, driver
  flags, brightness cap, the hue bands the color policy uses, bluetooth
  name and standby level
- `src/colors.*` - the color pipeline (HSV to RGB, gamma, the no-violet and
  reduced-blue rules, the after-gamma dimmer). Pure C++ with no Arduino
  dependencies, so the same code builds on the host and is covered by
  `test/test_colors.cpp`
- `src/audio.*` - PCM frame energy (stage-3 seed). Also host-testable
- `src/main.cpp` - the strip driver, the patterns, the Bluetooth sink,
  and a serial console for live tuning

Build, flash, watch (if `pio` is not found in a new terminal, run
`source ~/.bashrc` or reopen the terminal, the PATH line is there):

    pio run
    pio run -t upload
    pio device monitor

Control without the monitor:

    ./ctl.py                # interactive, q quits
    ./ctl.py p + + - g o k  # one-shot keys

Port defaults to /dev/ttyUSB0, override with BPML_PORT. Stdlib python3,
no extra packages needed.

Host-side checks for the color and audio logic:

    g++ -std=c++17 -Wall -Wextra -Isrc src/colors.cpp src/audio.cpp test/test_colors.cpp -o /tmp/test_colors && /tmp/test_colors

## Tuning the strip

The sketch talks at 115200 baud. Keys: `p` next pattern, `+`/`-`
brightness, `g` gamma on/off, `o` color order, `k` 400/800 kHz, `?` help.

Bench-verified on this string: RGB color order, 400 kHz timing. Both are
defaults in `config.h` now. If the string is ever rewired or replaced,
re-check with `diag` and `k`.

The `diag` and `ramp` patterns are raw on purpose, they ignore the
brightness keys (and ramp responds to `g`). They are calibration
references: diag shows fixed channel values, ramp shows the grayscale
staircase 0 to 255. On ramp, toggle `g` and compare: with gamma the low
end looks smooth, without it the first bulbs jump from black to bright.
That unevenness is the "some RGB values looked odd" effect: it is missing
gamma, not broken pixels.

Brightness is a linear dimmer applied to the final gamma-corrected
color, so 40/255 really is about 16 percent of full and the whole range
is usable. The rule underneath, learned three times: the gamma table
must only ever see full-intensity colors, and all intensity variation
(master brightness, standby, glow, twinkle decay, chase tail) is linear
dimming after it, through `levelColor` and `dim`. Encoding intensity in
the HSV value sends it through the power-2.5 curve and the table's
floor, which kills the smaller channels first: master dimming went
black below level 50, standby came out pure red, dying twinkles flashed
red. Standby is amber rather than white because a white-ish color at
standby brightness reads cold to the eye.

The color rules live in `config.h` as hue bands: 236 to 335 degrees is
violet and purple, never shown, it jumps to dim blue or pink. 200 to 236
is blue, dimmed to about 60 percent. Christmas palette colors are chosen
inside the allowed ranges, the `cycle` pattern shows the rule in motion.

On top of that there is a stronger switch, the christmas palette
(`XMAS_PALETTE_DEFAULT` in config.h, toggle live with `x`): only the
red-orange-yellow-green arc plus warm white exists. Every hue above
170 degrees projects into the arc (blue and violet land on the green or
red edge), and the twinkle palette drops its ice-blue and pink entries.
In cycle mode the sweep sticks to the arc instead of roaming the full
wheel. This is the radical no-blue, no-violet guarantee.

## Bluetooth

The device shows up in the phone's Bluetooth settings as `BPMusicLights`.
Pair once, connect, play music from any app.

One firmware detail that matters: Arduino core 4.4 frees Classic
Bluetooth memory at boot unless the sketch overrides `btClassicInUse()`
(main.cpp does). Without that override the A2DP sink starts silently
dead, no errors, nothing discoverable. Do not remove the override.

Pairing: a fixed self-chosen code is not possible against modern phones,
they always negotiate SSP whose codes are stack-generated per pairing.
What the firmware does instead (configurable in `config.h`,
`PAIRING_REQUIRE_CONFIRM`): numeric comparison. The phone displays a
random 6-digit code during pairing, the same code is printed on the
serial console, and pairing completes only after the `y` key accepts
it (`./ctl.py y`). Ignoring the request lets the phone time out. Set
the config flag to false for plain just-works pairing.

The bond created before this feature stays valid: the gate only applies
to new pairings. To try it, delete the device on the phone and pair
again.

While no phone is connected, the classic patterns run and `p` cycles
them. When a phone connects, the strip goes to a dim amber standby, and
while PCM frames arrive it switches to the audio patterns: a separate
set, also cycled with `p` while connected. The state line shows both
selections (`pattern=... audio=...`). The full catalog with every
pattern's behavior and tuning knobs lives in `PATTERNS.md`; boot
defaults (pattern of choice without any serial commands) are
`DEFAULT_PATTERN` and `DEFAULT_AUDIO_PATTERN` in `config.h`.

The envelope has automatic gain: phone volume does not matter, any
track with sustained energy above the floor blinks full, beats attack
instantly and fade slowly. Paused music falls back to the amber standby
within a quarter second. The serial state line shows `bt=on` or
`bt=off`, and the `b` key prints the live Bluetooth stack status.

Glow tuning lives in `config.h`: `STANDBY_LEVEL` (silence brightness),
`AGC_FLOOR` (quietest sustained energy that reads full-scale),
`AGC_PEAK_HALFLIFE_MS` (gain adaptation), `GLOW_HUE_QUIET` and
`GLOW_SAT` (the color ramp), `COLOR_LEVEL`, and the waves/stripes
knobs, all listed in `PATTERNS.md`. Planned audio
patterns: beat detection via a cheap band filter, and band-blinking
(pixel groups reacting to low/mid/high bands) via Goertzel filters,
no FFT needed for either.

Planned, deliberately not built yet: a triple-blue blink on pairing and
triple-green on connection. Note that pairing only fires the first time
(or after unpairing on the phone), later connects are connections only.

## Status

Stage 1 done. Stage 2 done and phone-verified: pairing (numeric
comparison, 'y' gate, bond persists across power loss via NVS),
connection, audio reception. Deferred, in owner's priority order:
glow tuning (the energy scaling is a first guess), connection blinks
(triple-blue pairing, triple-green connection), then stage 3 beat
detection.

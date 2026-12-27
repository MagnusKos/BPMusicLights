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
- The BOOT button (GPIO0, pressed = LOW, on-board pull-up) is the
  pattern button: one press = the serial 'p' key on the active mode
  (cyclePattern() in main.cpp, edge-detected in the 20 ms frame loop).
  GPIO0 is a strapping pin: holding BOOT during power-up enters the
  ROM bootloader - the reflash entry. Don't wire anything else to it.
- String bench-verified: RGB color order, decodes both 400 and 800 kHz
  (400 is the default, kept for timing margin). Re-check with diag/'k'
  only if the wiring changes.
- Bench result: ~1.2 V drop along the string, no visible effect, owner
  accepted it. If tail pixels glitch at bright peaks later, the fix is
  tail-end power injection, not firmware.
- Brightness invariant, learned three times: the gamma table only ever
  sees full-intensity colors. ALL intensity control (master brightness,
  standby, glow, twinkle decay, chase tail) is post-gamma linear dimming
  via dim()/levelColor(), never HSV v. Violations show as red-shifted
  dying pixels, red standby, or black low-brightness patterns.
- CRITICAL for core 4.4: initArduino() frees Classic BT memory at boot
  unless btClassicInUse() returns true. main.cpp overrides it; without
  that override the A2DP sink starts silently dead (controller stopped,
  bluedroid UNINITIALIZED, phones see nothing, no error output). Diagnose
  with the 'b' serial key. The stack is now confirmed: controller=started
  bluedroid=ENABLED, mac printed, ~124KB heap cost.
- Color policy: the ONLY hue policy is the xmas arc (sanitize
  projects hues into 0..170 when xmas is on; config default ON, 'x'
  serial key, setXmasPalette in colors.cpp; the xmas palette is red,
  green, amber gold, picked via activePalette()). Classic mode has NO
  hue rules: sanitize is identity and cycle sweeps the full wheel.
  The stage-1 violet/blue rules were removed at owner's direction
  after scoping showed they only second-guessed authored colors. Do
  not reintroduce hue rules for authored colors.
- Architecture: two pattern sets. Classic patterns (P_* enum, main.cpp)
  render when disconnected; audio patterns (AP_* enum: glow, bright,
  color, waves, stripes, bands) render when connected and PCM frames flow.
  'p' cycles whichever set is active. All rendering goes through
  levelColor()/renderSolid so the post-gamma intensity invariant holds.
  The waves/stripes trigger logic is waveFired() in audio.cpp
  (host-tested). docs/Patterns.md is the canonical pattern catalog; keep it
  in sync when adding patterns. Boot defaults are DEFAULT_PATTERN /
  DEFAULT_AUDIO_PATTERN in config.h, matched by name at boot with a
  fallback + warning.
- Planned audio patterns (owner wants): beat detection (cheap IIR band
  filter + energy threshold; band-splitting itself is DONE: the bands
  pattern, 8 IIR biquads in audio.cpp, host-tested with tones, see the
  docs/Design.md agony-of-choice note for why no FFT/Goertzel). Full FFT
  (esp-dsp) only for spectrum visuals; flash is at ~85%, switch the
  partition scheme when adding it.
- Pairing: numeric comparison gated by 'y' (PAIRING_REQUIRE_CONFIRM in
  config.h). A fixed pairing code is impossible against modern phones
  (SSP codes are stack-generated); do not hunt for a fixed-PIN API, the
  IDF 6.1 header only offers fixed pins for legacy pairing.
- Channel calibration: bullet-pixel dies are unbalanced (green/blue
  hotter than red), amber reads as white without correction. Gains
  (CAL_*) are applied at the END of levelColor and in
  calibratedColor(), preceded by the per-channel black cut
  (BLACK_R/G/B in config, setBlackLevel in colors.cpp): output values
  at or below the cut render zero. RIDE RULE (the fix for the
  dying-gold-turns-red bug, learned on the bench): a color whose
  green is material (>= 1/6 of its brightest channel, post-gamma)
  dies with its green - when its rendered green is zero, red and
  blue render zero too, so warm colors never linger mono-red at the
  bottom; per-channel cuts alone cannot do this (each warm color's
  green ladder is its own: gold 130, warm white 197, amber 114
  post-gamma - no cut triple aligns them). With the rule the GREEN
  cut is the single death knob for warm colors; BLACK_R/BLACK_B only
  trim pure red/blue glow (and the floor probes; keep R <= G or warm
  reds get amputated). Trace-green colors (classic cycle's magenta
  end) are exempt. calibratedColor (diag/cal/probes) does NOT apply
  the rule - diagnostics show raw channels. Tune the gains on the
  'cal' pattern (white segment to neutral; 'c' cycles six
  tunables: 3 gains + 3 cuts, cutPtr() selector, gains step 16,
  cuts step 1). Tune the cuts on the 'floor' pattern: it fades GOLD
  to black in a loop (p0/p1/p2 pure R/G/B probes at the same fading
  level; obeys master; 'c' cycles CUTS ONLY, entering floor resets
  the selection and restarts the fade); cuts are ABSOLUTE
  post-master thresholds - tune at the running master; save the
  printed values as BLACK_* in config.h. The 'cal' pattern's path
  (and the floor probes) has no hue policy so it works in xmas mode
  too; diag/ramp stay fully raw on purpose. The baked defaults live
  in config.h (owner's current values: gains 255/200/110, cuts
  0/0/0). The calibration is CLOSED: the ride rule + the gains' own
  truncation carry the bottom end, and the low-intensity warm->gold
  shift is an accepted feature (blue's ladder is the shortest; see
  docs/Design.md).
- The chip is silicon rev v1.0 and that is fine for this stack. The old
  NuttX deprecation story is irrelevant here, we do not use NuttX.

## Plan of record

Arduino framework, ESP32-A2DP (pschatzmann) for audio reception, beat
detection on the PCM stream, RMT for pixel output.

Stages:
1. Bench bring-up, no BT: patterns, tuning tools, color policy. DONE,
   bench-verified.
2. A2DP sink, PCM frames in, connect-gating, pairing gate. DONE,
   phone-verified (pairing with 'y' confirm, bond survives power loss,
   audio + standby/glow work).
3. Beat detection driving the patterns. NOT STARTED.

Deferred queue, owner's order: connection blinks (triple-blue pairing /
triple-green connection), stage 3 (beat detection). Done and
bench-confirmed: glow tuning (AGC + musical envelope, src/audio.cpp,
host-tested). Done, awaiting the owner's bench session: the bands
pattern (verify the musical feel, BAND_* knobs if needed). Done and
baked: the floor black-level calibration (BLACK_*=0,0,0 - the ride
rule does the work; the low-intensity warm->gold shift accepted as a
feature) and the channel gains (blue gain 150 -> 110).

## Toolchain

PlatformIO Core 6.2.0, user-local install. Binary at
~/.platformio/penv/bin/pio; PATH is exported from ~/.bashrc (if a
terminal says "command not found", source ~/.bashrc or open a new one,
the installer itself never touches shell config). Versions pinned in
platformio.ini after a verified build: espressif32@9.0.0, Arduino
framework 4.4.0, Adafruit NeoPixel@1.16.0, ESP32-A2DP v1.8.12 pinned
by git tag (the library is absent from this registry mirror, GitHub is
the source). ESP32-A2DP v1.8.12 builds clean against core 4.4.0, no
platform downgrade needed. First build downloads the toolchain and
takes ~12 minutes; rebuilds are seconds.

Flash usage is 84% of the default app partition. If stage 3 needs room,
switch to a larger partition scheme (board_build.partitions) rather
than trimming code.

Host-side color and audio checks, no framework:
    g++ -std=c++17 -Wall -Wextra -Isrc src/colors.cpp src/audio.cpp test/test_colors.cpp -o /tmp/test_colors && /tmp/test_colors

Flash and monitor (release env, the default - no bench patterns/keys):
    pio run -t upload
    pio device monitor   (115200)
Bench env (adds diag/ramp/floor/cal + 'c'/'o'/'k', for retuning):
    pio run -e esp32dev-bench -t upload

Serial control tool, stdlib python3 only:
    ./ctl.py               # interactive
    ./ctl.py p + - g o k   # one-shot

## License

MPL-2.0 (LICENSE, SPDX + copyright lines in every source file;
copyright holder is "The BPMusicLights Authors" - the owner can
swap in a real name or handle). Deliberate choice after weighing
GPL-3: derivatives must republish this project's files with their
modifications and keep the notices, but their own additions may
stay closed. Deps: Arduino core LGPL-2.1+, NeoPixel LGPL-3.0,
ESP-IDF libs + ESP32-A2DP Apache-2.0 - all combine with MPL. The
default MPL-2.0 secondary license (GPL-3) keeps the upgrade path
open if the owner ever wants it back.

## Rules

Do not run git. The owner stages and commits himself. Write files and
report what changed. Do not add "for later" code or scaffolding nobody
asked for.

# Patterns

Two pattern sets: classic patterns run while no phone is connected,
audio patterns run while a phone is connected and music plays. The `p`
key (serial console, `./ctl.py p`) cycles whichever set is active. The
state line shows both selections, e.g. `pattern=twinkle audio=glow`.

Boot defaults come from `src/config.h`: `DEFAULT_PATTERN` and
`DEFAULT_AUDIO_PATTERN` accept any name from the lists below, so a
freshly flashed device starts in the pattern of choice with no serial
commands needed. Unknown names fall back to `static` and `glow` with a
warning on the console.

Common keys (both modes): `p` next pattern, `+`/`-` brightness, `g`
gamma, `x` xmas palette, `o` color order, `k` 400/800 kHz, `b` bluetooth
status, `y` accept pairing, `c` calibration channel, `?` help. Every
pattern renders through the same post-gamma dimming, so all of them obey
the master brightness and none of them collapses to red at low levels.

## Channel calibration

Discrete-RGB pixel strings usually run their green and blue dies 2-3x
hotter than red at the same current, which washes amber into white. The
firmware applies a per-channel linear gain at the very end of the color
pipeline (linear, because die efficiency is a linear scale: a 2x hotter
die needs gain ~188 in this perceptual domain, not 128).

To tune: switch to the `cal` pattern, press `c` repeatedly to cycle the
selected channel (none -> R -> G -> B -> none), and while a channel is
selected `+`/`-` adjust its gain in steps of 16 instead of brightness.

The target is the WHITE segment: tune G until it has no green tint, B
until it has no blue tint. Do NOT try to equalize the brightness of the
R, G and B segments: a correct display shows pure green ~3.4x brighter
than pure red by design (sRGB encodes the eye's spectral sensitivity),
so equalizing them over-dims green and blue.

When the white looks neutral, note the three values and bake them into
`CAL_R` / `CAL_G` / `CAL_B` in `config.h`, otherwise the tuning is lost
at reboot. The diag and ramp patterns stay uncalibrated on purpose:
they show what the strip is actually being sent.

## Classic patterns (no connection)

- `diag`: raw channel test. p0 red, p1 green, p2 blue, p3 white, p4
  gray, the rest off. Calibration only, ignores brightness, gamma and
  channel calibration. If p0 is not red the color order is wrong, press
  `o` until it is.
- `ramp`: grayscale staircase 0..255 across the strip, calibration for
  gamma (`g` toggles). The five black bulbs at the dark end with gamma
  on are expected: anything below 26/255 maps under one output step.
- `cal`: calibration screen. Four segments, red, green, blue, white,
  through the calibrated pipeline (unlike diag). Tune the channel
  gains here, see the calibration section below.
- `static`: the whole strip in one color, warm white in classic mode,
  red in xmas mode (the first palette entry of the active mode).
- `twinkle`: random bulbs light up in palette colors and fade out.
- `chase`: a comet in a palette color runs along the strip, the color
  changes every few seconds.
- `cycle`: a slow hue sweep, showing the color policy in motion: the
  violet band is skipped, blue is dimmed, and in xmas mode only the
  red-yellow-green arc exists.

## Audio patterns (connected, music playing)

All audio patterns ride the same amplitude envelope with automatic
gain: phone volume does not matter, any track with sustained energy
above the floor reaches full scale, beats attack instantly and fade
slowly. Paused music shows the dim amber standby; disconnect returns
to the classic pattern.

- `glow` (default): combined effect, hue and brightness follow the
  music. Green at quiet, gold at mid, red and bright at peaks.
  Knobs: `GLOW_HUE_QUIET`, `GLOW_SAT`, `STANDBY_LEVEL`, `AGC_FLOOR`,
  `AGC_PEAK_HALFLIFE_MS`.
- `bright`: brightness only, fixed amber. The classic glow. Knobs:
  `STANDBY_LEVEL`, the AGC knobs.
- `color`: hue only at a fixed level. Knob: `COLOR_LEVEL`.
- `waves`: the whole strip in one palette color; each loud wave steps
  to the next palette entry. Knobs: `WAVES_TRIGGER`,
  `WAVES_COOLDOWN_MS`, `WAVES_LEVEL`.
- `stripes`: the strip striped in palette colors (123123...); each
  loud wave rotates the whole stripe pattern (231231...). Knobs:
  `STRIPE_TRIGGER`, `STRIPE_COOLDOWN_MS`, `STRIPE_LEVEL`.

The waves and stripes colors come from the active palette: red, green
and amber gold in xmas mode; warm white, red, green, amber gold, ice
blue and pink in classic mode.

Planned: beat detection (cheap band filter, no FFT) and band-blinking
(pixel groups per frequency band, Goertzel filters are enough).

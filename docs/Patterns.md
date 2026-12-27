# Patterns

Two pattern sets: classic patterns run while no phone is connected,
audio patterns run while a phone is connected and music plays. The `p`
key (serial console, `./ctl.py p`) cycles whichever set is active; the
dev board's BOOT button does the same without a serial connection. The
state line shows both selections, e.g. `pattern=twinkle audio=glow`.

The four bench patterns (`diag`, `ramp`, `floor`, `cal` - wiring and
calibration tools) are compiled only in the bench build, `pio run -e
esp32dev-bench -t upload`; the release firmware cycles the real
patterns only (static, twinkle, chase, cycle).

Boot defaults come from `src/config.h`: `DEFAULT_PATTERN` and
`DEFAULT_AUDIO_PATTERN` accept any name from the lists below, so a
freshly flashed device starts in the pattern of choice with no serial
commands needed. Unknown names fall back to `static` and `glow` with a
warning on the console.

Every pattern renders through the same post-gamma dimming: all of them
obey the master brightness (`DEFAULT_BRIGHTNESS`, the `+`/`-` keys)
and each has its own `*_LEVEL` intensity. At low intensity warm
colors shift toward gold (the blue channel truncates first); this is
accepted behavior, see DESIGN.md. How levels, brightness and
calibration compose, and the rendering invariants, live in DESIGN.md.

## Classic patterns (no connection)

- `static`: the whole strip in one color, warm white in classic mode,
  red in xmas mode (the first palette entry of the active mode).
- `twinkle`: random bulbs light up in palette colors and fade out.
- `chase`: a comet in a palette color runs along the strip, the color
  changes every few seconds.
- `cycle`: a slow hue sweep: the full wheel in classic mode, the
  red-yellow-green arc in xmas mode.
  
### Benchmark patterns (available in benchmark build)

- `diag`: raw channel test. p0 red, p1 green, p2 blue, p3 white, p4
  gray, the rest off. Raw on purpose: no brightness, no gamma, no
  calibration. If p0 is not red the color order is wrong, press `o`
  until it is.
- `ramp`: grayscale staircase 0..255 across the strip, eyeball gamma
  with `g`. The five black bulbs at the dark end with gamma on are
  expected, see DESIGN.md. Raw like diag.
- `floor`: black-level calibration, the symptom replayed in a loop.
  The strip fades gold to black and restarts (about a 6 s cycle); the
  exponential decay slows as it falls, so the fade lingers exactly at
  the bottom levels the cut affects. p0/p1/p2 are pure red/green/blue
  bulbs at the same fading level, through the same gains and cuts.
  With the ride rule (a color with material green dies with its
  green — see DESIGN.md) the green cut is the single death knob:
  every warm color dies at its own ratio, so the fade sinks
  gold -> black with no red flash by construction. `c` cycles ONLY
  the three cuts (the gains never appear), `+`/`-` adjust the
  selected one in steps of 1; the red and blue cuts only trim the
  dim glow of the pure probes (keep R at or below G). The cuts are
  absolute output thresholds, so tune at the brightness the device
  runs, in lighting like the real one. The three printed values are
  exactly what to save as `BLACK_R`/`BLACK_G`/`BLACK_B` in config.h.
- `cal`: calibration screen. Four segments, red, green, blue, white,
  through the calibrated pipeline (unlike diag). Tune the channel
  gains here: `c` cycles the six tunables (three gains, three black
  cuts), `+`/`-` adjust the selected one (gains step 16, cuts step 1),
  the gain target is a neutral white segment. The black cuts are
  tuned on `floor`. The full method and the math: DESIGN.md.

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
- `bright`: brightness only, fixed amber. The classic glow; dims
  through gold at low envelope (the warm shift, see DESIGN.md).
  Knobs:
  `STANDBY_LEVEL`, the AGC knobs.
- `color`: hue only at a fixed level. Knob: `COLOR_LEVEL`.
- `waves`: the whole strip in one palette color; each loud wave steps
  to the next palette entry. Knobs: `WAVES_TRIGGER`,
  `WAVES_COOLDOWN_MS`, `WAVES_LEVEL`.
- `stripes`: the strip striped in palette colors (123123...); each
  loud wave rotates the whole stripe pattern (231231...). Knobs:
  `STRIPE_TRIGGER`, `STRIPE_COOLDOWN_MS`, `STRIPE_LEVEL`.
- `bands`: three pixel groups, one per frequency band: low below
  250 Hz, mid 250..2000, high above. Each group's brightness follows
  its own band's envelope: kicks pound the low group, vocals breathe
  the mid, hats sparkle the high. Colors: red, gold, green in xmas
  mode; red, green, blue in classic. Knobs: `BAND_ATTACK_MS` (swell
  time of a hit), `BAND_RELEASE_MS` (fade after),
  `BAND_AGC_HALFLIFE_MS` (how fast levels equalize; slow keeps verse
  dimmer than chorus), `BAND_AGC_FLOOR` and `BAND_DARK` (how dark a
  silent group goes). The filters and the IIR-vs-FFT story: DESIGN.md.

The waves and stripes colors come from the active palette: red, green
and amber gold in xmas mode; warm white, red, green, amber gold, ice
blue and pink in classic mode.

Planned: beat detection (cheap band filter, no FFT). The
band-splitting itself is done (the `bands` pattern, IIR biquads).

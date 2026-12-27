# Design notes

The why behind the firmware: the color pipeline, the calibration
method, the Bluetooth bring-up, the bench facts and the toolchain.
PATTERNS.md has the pattern catalog, README has the quick start.

## Color pipeline

Colors are expressed in HSV, converted at FULL intensity,
gamma-corrected, then dimmed. The invariant, learned three times:

    the gamma table only ever sees full-intensity colors; all
    intensity variation is linear dimming after it (levelColor/dim)

Encoding intensity in the HSV value sends it through the power-2.5
curve and the table's floor, which kills the smaller channels first.
The three incidents: master brightness below level 50 went black; the
connected standby came out pure red; dying twinkle pixels flashed red
on their last visible step.

Gamma (about 2.5) exists because linear PWM steps look huge and
uneven at the low end: the "some RGB values looked odd" effect was
missing gamma, not broken pixels. On the ramp pattern the bottom five
bulbs are black with gamma on: anything below 26/255 maps under one
output step. The standby color is amber rather than white because a
white-ish color at standby brightness reads cold to the eye (mesopic
desaturation).

## Levels and brightness

All integer math: final output = 255 * level / 256 * master / 256.
The master (`DEFAULT_BRIGHTNESS`, the `+`/`-` keys, resets at
reboot) scales every calibrated pattern; the `*_LEVEL` constants set
each pattern's intensity relative to the others. A pattern at level
180 under master 120 renders 83 out of 255. The diag and ramp
patterns ignore the master. `STANDBY_LEVEL` does two jobs: the
paused-connected standby and the glow ramp's silence floor.

## Channel calibration

Two knobs per channel, both applied at the very end of the color
pipeline. The gain (`CAL_R`/`CAL_G`/`CAL_B`) fixes die imbalance:
discrete-RGB pixel strings usually run their green and blue dies
2-3x hotter than red at the same current, which washes amber into
white. Linear gain, because die efficiency is a linear scale and PWM
duty is exactly linear. Per-channel gamma would be the wrong tool: it
would make channel ratios drift with intensity, which is the
color-pipeline red-collapse bug reborn as a feature. In this
perceptual domain a 2x hotter die needs a gain of about 188, not 128:
halving the duty means multiplying the perceptual value by
0.5^(1/2.2).

The black cut (`BLACK_R`/`BLACK_G`/`BLACK_B`) fixes the bottom end.
The bench eventually showed the symptom is not per-channel onset
(all three channels visibly glow at value 1 on this string) but
channel quantization: warm colors carry green at 45-77% of red,
so integer truncation kills their green several fade levels before
their red, and they pass through a pure-red phase on the way out.
Per-channel cuts cannot fix that — each warm color's green ladder
is its own (gold 130 post-gamma, warm white 197, amber 114), and an
exhaustive host scan found no cut triple keeping all three hue-true
at once. The fix is the ride rule, applied at the very end of
levelColor: a color whose green is material (at least a sixth of
its brightest channel) dies with its green — when its rendered
green is zero, red and blue render zero too. Green is what makes
red read as a warm color; without it the pixel goes dark instead of
lingering mono-red. Trace-green colors (the magenta end of the
classic cycle sweep, green a fifteenth or less of the max) are
exempt: losing that green does not shift the hue.

To tune the gain: switch to the `cal` pattern, press `c` repeatedly
to cycle the six tunables (none, R/G/B gain, R/G/B cut), and while a
tunable is selected `+`/`-` adjust it (gains in steps of 16, cuts in
steps of 1) instead of brightness.

The target is the WHITE segment: tune G until it has no green tint,
B until it has no blue tint. Do NOT try to equalize the brightness of
the R, G and B segments: a correct display shows pure green ~3.4x
brighter than pure red by design (sRGB encodes the eye's spectral
sensitivity), so equalizing them over-dims green and blue.

To tune the black cut: switch to the `floor` pattern. It replays the
symptom in a loop: the whole strip fades gold to black (exponential
decay, restarting about every 6 s) and the decay slows as it falls,
so the fade dwells longest exactly at the bottom levels the cut
affects — the fading IS the brightness search, visiting every low
level every cycle, so there is no wrong operating point to tune at.
p0/p1/p2 are pure red/green/blue bulbs at the same fading level,
through the same cuts and gains, showing each channel's own death.
With the ride rule the procedure is one knob: `c` selects the green
cut, `+`/`-` move it until the fade dies where dim warm content
should end — the last visible frame is gold, then black; a lone red
or green dot cannot happen for ridden colors. The red and blue cuts
only trim the pure probes: raise them if the pure red or blue bulb
still glows below where pure colors should die, and keep the red
cut at or below the green cut — a red cut past green's death
amputates warm reds and the fade ends green-ish. The cut is an
absolute output threshold applied after the master dim, so tune at
the master the device actually runs and re-check if the master
changes. Save the printed values as `BLACK_R` / `BLACK_G` /
`BLACK_B` in config.h. Warm colors then fade to true black instead
of lingering red. Tune in lighting like the real one: the threshold
is a property of die, eye and room, and a cut set under bench light
under-cuts at night.
(Five earlier designs are retired: a 1..64 staircase glowed almost
everywhere in room light; a dual-half staircase was unreadable on a
jagged string where position carries no information; a swept shared
value plus a six-way channel cycle had too many moving parts to
reason about; a frozen single-level display tuned at the wrong
operating point — white at value 11 still reads as a quarter of full
brightness through the eye's inverse gamma; and per-channel cuts
alone, which the scan proved cannot keep warm white, gold and amber
hue-true together. The fading symptom plus the ride rule is the
minimal instrument.)

The calibration is closed: cuts are all zero (the ride rule plus the
gains' own truncation do all the work), and the blue gain was lowered
on the bench to 110 (config.h: 255/200/110). One behavior is
accepted as a feature: at low intensity warm colors shift toward
gold. Blue's ladder is the shortest (the blue channel is 45-51% of
red post-gamma and carries the smallest gain), so blue truncates
away a few fade levels before the pixel dies — a fading warm-white
twinkle reads white -> gold -> black, and the `bright` audio pattern
glows near-white at full envelope and gold when dim. The eye's own
brightness-dependent hue shift (dim reds read warmer) amplifies it.

When the white looks neutral, note the three values and bake them
into `CAL_R` / `CAL_G` / `CAL_B` in `config.h`, otherwise the tuning
is lost at reboot. Expect maximum brightness to drop a little: a hot
channel's gain caps its ceiling, and a dim channel cannot be boosted
past full duty. The diag and ramp patterns stay uncalibrated on
purpose: they show what the strip is actually being sent.

## Color policy

Exactly one hue policy remains: the christmas palette
(`XMAS_PALETTE_DEFAULT`, the `x` key) is a mode — in xmas mode only
hues 0 to 170 (`HUE_XMAS_MAX`) exist and everything above projects
into the arc; that projection lives in `sanitize()` and is the whole
policy. Classic mode has no hue rules at all: `sanitize()` is the
identity, authored colors (palette entries, band colors, the glow
ramp) render exactly as written, and the cycle pattern sweeps the
full wheel. The stage-1 violet/blue rules were retired at the
owner's direction: after scoping showed they only second-guessed
authored colors (dimmed ice blue, shifted bands blue), the remaining
rule on cycle's generated sweep was removed too.

## Audio envelope

The A2DP stream reader computes per-frame energy (`pcmLevel`), feeds
an AGC peak follower (rises instantly, halves in about
`AGC_PEAK_HALFLIFE_MS`, never below `AGC_FLOOR`) and an asymmetric
envelope (instant attack, slow release). Phone volume does not
matter: any track with sustained energy above the floor reaches full
scale. The glow maps the envelope to hue (`GLOW_HUE_QUIET`, green at
quiet, to red at full blast) and to level (a squared contrast curve,
so beats pop). Waves and stripes step on envelope triggers
(`waveFired`, one trigger and cooldown per pattern).

## The agony of choice: IIR, Goertzel or FFT

For splitting audio into a few fixed bands, three tools compete:

- IIR biquads (the choice): eight cascaded second-order filters,
  about 1 KB of code, no tables, no library, roughly 1 percent CPU,
  processing per sample in the audio callback, no block buffering.
  Wide bands come naturally, but steep skirts need cascading: the
  mid band carries four stages (two highpass, two lowpass) after a
  single highpass let the bass leak in at 82/255, caught by the tone
  tests. Per-band AGC uses a higher floor (`BAND_AGC_FLOOR`) than
  the glow's, so residual filter leakage normalizes to dim, never
  to a visible glow.
- Goertzel: one filter is one DFT bin, about 43 Hz wide for a
  1024-sample block at 44.1 kHz. Cheap per bin, but bandwidth costs
  linearly: a treble band of 3..12 kHz is ~200 bins, the FFT rebuilt
  badly. The right tool for single-frequency probes (DTMF), not for
  wide bands.
- FFT (esp-dsp or arduinoFFT): the whole spectrum for about 20..50
  KB of flash and ~5 percent CPU, block-based with block latency.
  Earns the cost only in a real spectrum visualizer with many bands;
  that pattern is also the trigger to switch the partition scheme
  (the app partition runs at about 85 percent).

The bands pattern needs three wide, fixed bands, so IIR won. The
proof is executable: test_colors.cpp feeds 100 Hz, 1 kHz and 8 kHz
tones through the real filters and each lights exactly its own
group; a wider sweep from 40 Hz to 16 kHz confirms the routing and
the crossover blending.

The band envelope is deliberately different from the glow's: the
glow's instant attack read as an old light bulb with jumping voltage
on per-band content (every note attack strobes its group). Bands use
a time-based musical envelope instead: attack and release in
milliseconds (BAND_ATTACK_MS / BAND_RELEASE_MS, independent of the
callback rate), a near-black floor (BAND_DARK) for real dark-to-full
contrast, and a slow AGC (BAND_AGC_HALFLIFE_MS in seconds) so only
phone volume and track level equalize while verses stay dimmer than
choruses. Verified by simulation: 120 bpm kick bursts render 195/255
on the hit and 15/255 in the gap, with verse/chorus dynamics kept.

## Bluetooth internals

- A2DP sink via ESP32-A2DP, pinned v1.8.12 by git tag (the library is
  not in the PlatformIO registry mirror, GitHub is the source). It
  builds clean against Arduino core 4.4 / IDF 6.1.
- CRITICAL: Arduino core 4.4's initArduino() frees Classic Bluetooth
  memory at boot unless `btClassicInUse()` returns true. main.cpp
  overrides it. Without that override the sink starts silently dead:
  controller stopped, bluedroid UNINITIALIZED, nothing discoverable,
  no errors anywhere. Diagnose with the `b` key.
- A fixed pairing code is impossible against modern phones: they
  always negotiate SSP, whose codes are stack-generated per pairing,
  and the IDF 6.1 header offers fixed pins only for legacy pairing,
  which phones never negotiate. The gate is numeric comparison: the
  phone shows a random 6-digit code, the same code prints on the
  serial console, and pairing completes only after the `y` key
  (`PAIRING_REQUIRE_CONFIRM`; set it false for plain just-works).
  The bond persists across power loss (NVS link key). To re-trigger
  pairing, delete the device on the phone.
- Planned, deliberately not built yet: a triple-blue blink on
  pairing and triple-green on connection. Pairing only fires the
  first time (or after unpairing); later connects are connections
  only.

## Bench facts (this string)

- RGB color order, decodes both 400 and 800 kHz. 400 is the default,
  kept for timing margin on the below-spec 3.3V data signal. Re-check
  with `diag` and the `k` key if the wiring ever changes.
- About 1.2 V drop along the string, no visible effect, owner
  accepted it. If tail pixels ever glitch at bright peaks, inject 5V
  at the far end.
- Clean PSU cycling, one-hour soak without failures.
- 3.3V data into 5V pixels is below the datasheet threshold but works
  in practice; a 74AHCT125 level shifter is the fix if it ever
  doesn't.
- Keep the pixel wiring away from the board antenna: WS281x data
  lines radiate noise into the 2.4GHz band, where the Bluetooth
  lives.
- Power budget: 50 pixels at full white draw about 3 A (roughly
  60 mA per pixel).

## Toolchain notes

PlatformIO Core 6.2.0, user-local install (`~/.platformio/penv/bin`,
PATH line in `~/.bashrc`; the installer never touches shell config).
Versions pinned in `platformio.ini` after verified builds:
espressif32@9.0.0, Arduino framework 4.4.0, Adafruit
NeoPixel@1.16.0, ESP32-A2DP v1.8.12. Flash usage is about 84% of the
default app partition; if stage 3 needs room, switch to a larger
partition scheme rather than trimming code. The first build downloads
the toolchain and takes about 12 minutes.

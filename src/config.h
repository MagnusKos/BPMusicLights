// SPDX-FileCopyrightText: 2026 The BPMusicLights Authors
// SPDX-License-Identifier: MPL-2.0
#pragma once
#include <stdint.h>

// --- wiring ---
constexpr int LED_PIN = 27;     // data pin (allowed: 16,17,18,25,26,27)
constexpr int LED_COUNT = 50;   // bulbs on the string

// The dev board's BOOT button: GPIO0, pressed = LOW (on-board pull-up).
// A press acts like the serial 'p' key - cycles the active pattern set.
// GPIO0 is a strapping pin: holding BOOT during power-up enters the ROM
// bootloader instead, which is also the reflash entry.
constexpr int BUTTON_PIN = 0;

// --- driver flags to tune against the real string ---
// Bench-verified: this string decodes both 400 and 800 kHz. 400 is kept
// for the wider timing margin on the below-spec 3.3V data signal.
constexpr bool LED_KHZ400_DEFAULT = true;

// --- power ---
// 50 pixels * 60 mA * (120/255)^2 ~ 0.65 A typical, well under the 3 A PSU.
constexpr uint8_t DEFAULT_BRIGHTNESS = 120;   // global cap, 255 = unlimited

// --- christmas palette ---
// true = only the red-orange-yellow-green arc exists: every hue above
// HUE_XMAS_MAX projects into the arc, and the xmas palette is red,
// green and amber gold (no white). The standby amber is a separate
// constant and stays. Toggle live with the 'x' serial key.
constexpr bool XMAS_PALETTE_DEFAULT = true;
constexpr uint16_t HUE_XMAS_MAX = 170;     // arc: red(0) -> gold -> green(170)

constexpr uint8_t FRAME_MS = 20;           // ~50 fps

// --- bluetooth (stage 2) ---
constexpr const char* BT_NAME = "BPMusicLights";
constexpr uint32_t AUDIO_TIMEOUT_MS = 250;  // no PCM frames this long -> standby

// Warm-white standby level, applied AFTER gamma via levelColor().
// This is not an HSV value: encoding it there re-created the red-collapse
// bug (v=45 -> gamma table -> (3,2,2) -> dim -> pure red).
// 30 after bench feedback: 45 read as too bright.
constexpr uint8_t STANDBY_LEVEL = 30;

// --- channel calibration (bullet-pixel die balance) ---
// Discrete-RGB pixels usually run green/blue hotter than red, which
// washes amber into white. Tune live with 'c' + '+/-' on the console,
// then bake the values that looked right here. 255 = unchanged.
// Owner-baked bench values; calibration closed (blue gain lowered on
// the bench; cuts stay zero - the ride rule carries the bottom end).
constexpr uint8_t CAL_R = 255;
constexpr uint8_t CAL_G = 200;
constexpr uint8_t CAL_B = 110;

// --- black level (the bottom of the fade) ---
// With the ride rule (a color whose green is material dies with its
// green, see levelColor) the GREEN cut is the single death knob for
// every warm color: output values at or below the cut render zero.
// The red and blue cuts only trim the dim glow of pure red / pure
// blue content and the floor probes. Tune on the `floor` pattern at
// the master the device runs. 0 = unchanged.
constexpr uint8_t BLACK_R = 0;
constexpr uint8_t BLACK_G = 0;
constexpr uint8_t BLACK_B = 0;

// --- floor pattern: the fade loop that tunes the cuts above ---
// The strip fades gold to black and restarts; the exponential
// decay slows as it falls, dwelling at the bottom levels the cuts
// affect. p0/p1/p2 show pure R/G/B at the same fading level.
constexpr uint8_t FLOOR_FADE_START = 40;   // restart level of the loop
constexpr uint8_t FLOOR_FADE_RATE = 4;     // decay per 256 per frame
constexpr uint8_t FLOOR_HOLD_FRAMES = 40;  // dark pause before restart

// --- audio glow tuning ---
// AGC_FLOOR: the quietest sustained audio energy that still reads as
// full-scale (sustained content at/below this stays dim). Set so that
// phone volume does not matter: any volume above the floor blinks full.
constexpr uint8_t AGC_FLOOR = 64;
// AGC reference decay: the peak halves about every this many ms.
constexpr uint16_t AGC_PEAK_HALFLIFE_MS = 800;

// --- audio glow color ramp (combined hue + brightness) ---
// Hue sweeps from green at quiet to red at loudest, through gold.
// Brightness follows the same envelope via glowLevel().
constexpr uint16_t GLOW_HUE_QUIET = 130;  // green end of the ramp
constexpr uint8_t GLOW_SAT = 220;         // punchy but not neon
constexpr uint8_t COLOR_LEVEL = 180;      // fixed level for the color-only glow

// --- bands pattern ---
// Higher than the glow's AGC_FLOOR on purpose: out-of-band filter
// leakage must normalize to standby-dim, never to a visible glow.
constexpr uint8_t BAND_AGC_FLOOR = 96;
// Musical envelope, in milliseconds (the count-based glow envelope
// read as an old light bulb with jumping voltage here):
constexpr uint16_t BAND_ATTACK_MS = 80;          // swell time of a band hit
constexpr uint16_t BAND_RELEASE_MS = 150;        // fade time after the hit
constexpr uint16_t BAND_AGC_HALFLIFE_MS = 4000;  // slow AGC: phrases keep dynamics
constexpr uint8_t BAND_DARK = 4;                 // level of a silent band group

// --- waves pattern: static color, stepped by loud waves ---
constexpr uint8_t WAVES_TRIGGER = 200;      // envelope that counts as a wave
constexpr uint16_t WAVES_COOLDOWN_MS = 350; // min time between color steps
constexpr uint8_t WAVES_LEVEL = 180;        // display level of the static color

// --- stripes pattern: palette stripes rotated by loud waves ---
constexpr uint8_t STRIPE_TRIGGER = 160;      // envelope that rotates the stripes
constexpr uint16_t STRIPE_COOLDOWN_MS = 250; // min time between rotations
constexpr uint8_t STRIPE_LEVEL = 180;        // display level of the stripes

// --- boot defaults: flash and go, no serial needed ---
// Any name from PATTERNS.md. Unknown names fall back (static / glow)
// with a warning on the console.
constexpr const char* DEFAULT_PATTERN = "chase";
constexpr const char* DEFAULT_AUDIO_PATTERN = "stripes";

// --- pairing ---
// A fixed, self-chosen pairing code is not possible against modern phones:
// they always negotiate SSP, whose codes are stack-generated per pairing.
// true = numeric comparison: the phone shows a random 6-digit code, the same
// code is printed on our serial console, and pairing completes only after
// the 'y' key accepts it. false = just works (any phone pairs silently).
constexpr bool PAIRING_REQUIRE_CONFIRM = true;

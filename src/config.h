#pragma once
#include <stdint.h>

// --- wiring ---
constexpr int LED_PIN = 27;     // data pin (allowed: 16,17,18,25,26,27)
constexpr int LED_COUNT = 50;   // bulbs on the string

// --- driver flags to tune against the real string ---
// Bench-verified: this string decodes both 400 and 800 kHz. 400 is kept
// for the wider timing margin on the below-spec 3.3V data signal.
constexpr bool LED_KHZ400_DEFAULT = true;

// --- power ---
// 50 pixels * 60 mA * (120/255)^2 ~ 0.65 A typical, well under the 3 A PSU.
constexpr uint8_t DEFAULT_BRIGHTNESS = 120;   // global cap, 255 = unlimited

// --- color policy ---
// Violet/purple hues in [HUE_VIOLET_MIN, HUE_VIOLET_MAX) are never shown:
// they project to the nearest band edge (dim blue or pink).
constexpr uint16_t HUE_VIOLET_MIN = 236;
constexpr uint16_t HUE_VIOLET_MAX = 335;   // above this is pink, allowed
// Pure blue hues in [HUE_BLUE_MIN, HUE_VIOLET_MIN) get dimmed.
constexpr uint16_t HUE_BLUE_MIN = 200;
constexpr uint8_t BLUE_DIM_NUM = 150;      // dim factor: 150/255 of value

// --- christmas palette ---
// true = only the red-orange-yellow-green arc (plus warm white): every
// hue above HUE_XMAS_MAX projects into the arc, and the twinkle palette
// drops its blue and pink entries. Radically no blue, no violet.
// Toggle live with the 'x' serial key.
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

// --- audio glow tuning ---
// AGC_FLOOR: the quietest sustained audio energy that still reads as
// full-scale (sustained content at/below this stays dim). Set so that
// phone volume does not matter: any volume above the floor blinks full.
constexpr uint8_t AGC_FLOOR = 64;
// AGC reference decay: the peak halves about every this many ms.
constexpr uint16_t AGC_PEAK_HALFLIFE_MS = 800;

// --- pairing ---
// A fixed, self-chosen pairing code is not possible against modern phones:
// they always negotiate SSP, whose codes are stack-generated per pairing.
// true = numeric comparison: the phone shows a random 6-digit code, the same
// code is printed on our serial console, and pairing completes only after
// the 'y' key accepts it. false = just works (any phone pairs silently).
constexpr bool PAIRING_REQUIRE_CONFIRM = true;

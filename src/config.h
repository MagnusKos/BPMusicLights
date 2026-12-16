#pragma once
#include <stdint.h>

// --- wiring ---
constexpr int LED_PIN = 27;     // data pin (allowed: 16,17,18,25,26,27)
constexpr int LED_COUNT = 50;   // bulbs on the string

// --- driver flags to tune against the real string ---
// Most 5V WS2811 strings run 800 kHz. If colors flicker or land on wrong
// bulbs, toggle with 'k' from the serial console (400 kHz variant exists).
constexpr bool LED_KHZ400_DEFAULT = false;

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

constexpr uint8_t FRAME_MS = 20;           // ~50 fps

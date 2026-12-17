#pragma once
#include <stdint.h>

// Color pipeline, pure C++ with no Arduino dependencies so it builds and
// tests on the host: Hsv -> sanitize() -> hsvToRgb() -> gammaCorrect().

struct Rgb {
    uint8_t r, g, b;
};

struct Hsv {
    uint16_t h;  // 0..359 degrees
    uint8_t s;   // 0..255
    uint8_t v;   // 0..255
};

// Enforce the color policy: no violet/purple, reduced blue.
Hsv sanitize(Hsv c);

// Standard HSV conversion, integer math, hue in degrees.
Rgb hsvToRgb(Hsv c);

// Perceptual gamma (~2.5) lookup. Fixes the "low values look wrong" issue
// typical for WS2811: linear steps are huge and oversaturated at the bottom.
Rgb gammaCorrect(Rgb c);

// Linear master dimmer for the final color. Runs AFTER gammaCorrect on
// purpose: dimming the HSV value before gamma raises the level to the
// power 2.5 and collapses the lower half of the brightness range to black.
Rgb dim(Rgb c, uint8_t level);

// Christmas palette, violet excluded by construction.
extern const Hsv PALETTE[];
extern const int PALETTE_SIZE;

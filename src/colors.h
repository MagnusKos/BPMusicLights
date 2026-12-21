// SPDX-FileCopyrightText: 2026 The BPMusicLights Authors
// SPDX-License-Identifier: MPL-2.0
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

// Mode projection: in xmas palette mode, hues outside the arc project
// into it. In classic mode, authored colors (palette, band colors, glow
// ramp) pass through untouched.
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

// A base color at a perceptual level: convert at FULL intensity, gamma,
// then dim by level and master. Levels must never be encoded in the HSV
// value instead: v=30 through the gamma table collapses pink to pure red
// (the dying-twinkle bug) and v=45 collapsed warm white the same way
// (the standby bug). Colors whose green is material (a sixth of the
// brightest channel) die with their green: once green renders zero the
// whole color renders black, never mono-red or mono-blue.
Rgb levelColor(Hsv base, uint8_t level, uint8_t master, bool gamma = true);

// Per-channel calibration for unbalanced LED dies (discrete-RGB bullet
// pixels typically run green and blue 2-3x hotter than red, so amber
// reads as white). Gains are 0..255, 255 = unchanged. Applied at the
// very end of levelColor; the raw diag/ramp/floor paths stay uncalibrated.
void setCalibration(uint8_t r, uint8_t g, uint8_t b);

// Per-channel black level: output values at or below the cut render
// zero. With the ride rule the green cut is the death knob for warm
// colors; the red and blue cuts trim pure red / pure blue glow. 0 =
// unchanged.
void setBlackLevel(uint8_t r, uint8_t g, uint8_t b);

// A raw RGB color through the output stages only (gamma, level and
// master dim, channel calibration), no hue policy. For the
// calibration screen and the floor probes, which must show the real
// channels in every palette mode.
Rgb calibratedColor(Rgb c, uint8_t level, uint8_t master, bool gamma);

// Standby/glow color: amber, saturated enough to stay warm at low levels
// where the eye desaturates white-ish colors toward cold gray.
extern const Hsv STANDBY_COLOR;

// Christmas palette mode: when on, only the red-orange-yellow-green
// arc exists; every other hue projects into it. Bench-toggleable at
// runtime, default comes from config.h.
bool xmasPalette();
void setXmasPalette(bool on);

// Christmas palette, violet excluded by construction.
extern const Hsv PALETTE[];
extern const int PALETTE_SIZE;
extern const Hsv PALETTE_XMAS[];
extern const int PALETTE_XMAS_SIZE;

// SPDX-FileCopyrightText: 2026 The BPMusicLights Authors
// SPDX-License-Identifier: MPL-2.0
#include "colors.h"
#include <cmath>
#include "config.h"

static bool xmasMode = XMAS_PALETTE_DEFAULT;

bool xmasPalette() { return xmasMode; }

void setXmasPalette(bool on) { xmasMode = on; }

static uint8_t calR = CAL_R, calG = CAL_G, calB = CAL_B;
static uint8_t blkR = BLACK_R, blkG = BLACK_G, blkB = BLACK_B;

// Final output stage per channel: values at or below the black cut
// render zero (equalized glow onset), then the die-balance gain.
static uint8_t outStage(uint8_t v, uint8_t cut, uint8_t gain) {
    if (v <= cut) return 0;
    if (gain == 255) return v;  // >>8 math alone tops out at 253
    return (uint8_t)((uint16_t)v * gain >> 8);
}

void setCalibration(uint8_t r, uint8_t g, uint8_t b) {
    calR = r;
    calG = g;
    calB = b;
}

void setBlackLevel(uint8_t r, uint8_t g, uint8_t b) {
    blkR = r;
    blkG = g;
    blkB = b;
}

Rgb calibratedColor(Rgb c, uint8_t level, uint8_t master, bool gamma) {
    if (gamma) c = gammaCorrect(c);
    const Rgb out = dim(dim(c, level), master);
    return {outStage(out.r, blkR, calR), outStage(out.g, blkG, calG),
            outStage(out.b, blkB, calB)};
}

Hsv sanitize(Hsv c) {
    if (xmasMode) {
        // Christmas mode: only the red-orange-yellow-green arc exists.
        // Out-of-arc hues project to the nearest edge (green or red).
        if (c.h > HUE_XMAS_MAX) {
            c.h = (c.h - HUE_XMAS_MAX < 360 - c.h) ? HUE_XMAS_MAX : 0;
        }
    }
    // Classic mode: authored colors are trusted as authored.
    return c;
}


Rgb hsvToRgb(Hsv in) {
    const uint32_t hp = in.h % 360;
    const uint32_t region = hp / 60;           // 0..5
    const uint32_t f = hp % 60;                // 0..59
    const uint32_t v = in.v;
    const uint32_t c = v * in.s / 255;         // chroma
    const uint32_t p = v - c;
    const uint32_t ramp = c * f / 60;          // 0..c
    const uint32_t t = p + ramp;               // rising toward v
    const uint32_t q = v - ramp;               // falling from v
    uint32_t r, g, b;
    switch (region) {
        case 0: r = v; g = t; b = p; break;    // red -> yellow
        case 1: r = q; g = v; b = p; break;    // yellow -> green
        case 2: r = p; g = v; b = t; break;    // green -> cyan
        case 3: r = p; g = q; b = v; break;    // cyan -> blue
        case 4: r = t; g = p; b = v; break;    // blue -> magenta
        default: r = v; g = p; b = q; break;  // magenta -> red
    }
    return {(uint8_t)r, (uint8_t)g, (uint8_t)b};
}

static const uint8_t* gammaTable() {
    static uint8_t table[256];
    static bool init = false;
    if (!init) {
        for (int i = 0; i < 256; i++) {
            table[i] = (uint8_t)lroundf(powf((float)i / 255.0f, 2.5f) * 255.0f);
        }
        init = true;
    }
    return table;
}

Rgb gammaCorrect(Rgb c) {
    const uint8_t* t = gammaTable();
    return {t[c.r], t[c.g], t[c.b]};
}

Rgb dim(Rgb c, uint8_t level) {
    // Master brightness on the gamma-corrected color, kept after gamma on
    // purpose. In the value domain the dimming went through the power-2.5
    // curve: level 40 showed as 1% of full output, and table rounding
    // turned dim warm white into pure red (only the largest channel
    // survived). Linear scaling here keeps channel ratios intact.
    if (level == 255) return c;  // >>8 math alone tops out at 253
    return {
        (uint8_t)((uint16_t)c.r * level >> 8),
        (uint8_t)((uint16_t)c.g * level >> 8),
        (uint8_t)((uint16_t)c.b * level >> 8),
    };
}

Rgb levelColor(Hsv base, uint8_t level, uint8_t master, bool gamma) {
    Rgb rgb = hsvToRgb(sanitize(base));
    if (gamma) rgb = gammaCorrect(rgb);
    Rgb out = dim(dim(rgb, level), master);
    // last stage: the string's own die balance
    const uint8_t r = outStage(out.r, blkR, calR);
    const uint8_t g = outStage(out.g, blkG, calG);
    const uint8_t b = outStage(out.b, blkB, calB);
    // Ride rule: a color whose green is material (a sixth of its
    // brightest channel) dies with its green. Green is what makes
    // red read as a warm color, so once it renders zero the pixel
    // goes dark instead of lingering mono-red. Per-channel cuts
    // alone cannot do this: every warm color's green ladder is its
    // own (gold 130 post-gamma, warm white 197, amber 114), so no
    // cut values align them all. Trace-green colors (the magenta
    // end of the classic cycle sweep) are exempt by the 1/6 test.
    const uint8_t mx = rgb.r > rgb.g ? (rgb.r > rgb.b ? rgb.r : rgb.b)
                                     : (rgb.g > rgb.b ? rgb.g : rgb.b);
    if (g == 0 && (uint16_t)rgb.g * 6 >= mx) return {0, 0, 0};
    return {r, g, b};
}

const Hsv STANDBY_COLOR = {30, 140, 255};  // amber ember

const Hsv PALETTE[] = {
    {35, 60, 255},    // warm white
    {0, 255, 255},    // red
    {130, 200, 255},  // green
    {36, 150, 255},   // amber gold
    {210, 140, 200},  // ice blue, dimmed further by policy
    {345, 110, 255},  // pink
};
const int PALETTE_SIZE = sizeof(PALETTE) / sizeof(PALETTE[0]);

const Hsv PALETTE_XMAS[] = {
    {0, 255, 255},    // red
    {130, 200, 255},  // green
    {36, 150, 255},   // amber gold
};
const int PALETTE_XMAS_SIZE = sizeof(PALETTE_XMAS) / sizeof(PALETTE_XMAS[0]);

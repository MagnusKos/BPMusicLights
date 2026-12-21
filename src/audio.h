// SPDX-FileCopyrightText: 2026 The BPMusicLights Authors
// SPDX-License-Identifier: MPL-2.0
#pragma once
#include <stdint.h>
#include "config.h"

// PCM frame energy for the stage-2 glow. Pure C++, host-testable.
// Input is 16-bit little-endian PCM, any channel count, as delivered
// by the A2DP stream reader callback.
uint8_t pcmLevel(const uint8_t* data, uint32_t byteLen);

// Glow envelope with AGC: turns raw frame energy into a display level
// where phone volume does not matter. peak/env are caller-held state
// (pass the same variables every callback). dtMs is time since the
// previous callback. Attack is fast, release slow, the AGC reference
// decays with AGC_PEAK_HALFLIFE_MS and never drops below floor.
uint8_t glowEnvelope(uint8_t level, uint32_t dtMs, uint16_t& peak, uint8_t& env,
                     uint8_t floor = AGC_FLOOR);

// Contrast curve for the display: squares the envelope so beats pop and
// quiet passages stay near standby. Returns the display level.
uint8_t glowLevel(uint8_t env, uint8_t standby);

// Hue for the combined glow: the envelope sweeps the hue from
// GLOW_HUE_QUIET (green) at silence to 0 (red) at full blast.
uint16_t glowHue(uint8_t env);

// Waves pattern trigger: fires when the envelope reaches the trigger
// level again after the cooldown. lastMs is caller-held state (the time
// of the last fire), updated only when the function returns true.
bool waveFired(uint8_t env, uint32_t now, uint32_t& lastMs,
               uint8_t trigger, uint16_t cooldownMs);

// --- frequency bands (IIR biquads) ---

// One second-order biquad, normalized RBJ cookbook coefficients.
struct BandFilter {
    float b0, b1, b2, a1, a2;
};

// One biquad's delay memory.
struct BandStage {
    float x1, x2, y1, y2;
};

// Per-band runtime state: cascaded biquad stages (mid uses four for
// steep skirts on both sides, low and high use two) plus the envelope
// machinery (AGC reference and display envelope).
struct BandState {
    BandStage s[4];
    uint16_t peak;
    uint8_t env;
};

// Low (<250 Hz), mid (~250..2000 Hz) and high (>2000 Hz) band filters
// for the given sample rate (44100 typical). Two cascaded biquads per
// band: f[0..1] low, f[2..3] mid, f[4..5] high.
void bandsInit(BandFilter f[6], float fs);

// Process a PCM block through all three bands: filter, rectify, mean,
// then per-band AGC envelope (floor BAND_AGC_FLOOR). stride selects
// the channel (2 = left of stereo). count is the total number of
// int16 samples in the buffer.
void bandsProcess(const int16_t* samples, uint32_t count, uint32_t stride,
                  uint32_t dtMs, BandFilter f[8], BandState s[3]);

// SPDX-FileCopyrightText: 2026 The BPMusicLights Authors
// SPDX-License-Identifier: MPL-2.0
#include "audio.h"
#include "config.h"
#include <cmath>

uint8_t pcmLevel(const uint8_t* data, uint32_t byteLen) {
    if (byteLen < 2) return 0;
    const int16_t* s = (const int16_t*)data;  // 16-bit PCM, any channel count
    const uint32_t n = byteLen / 2;
    uint32_t acc = 0, count = 0;
    for (uint32_t i = 0; i < n; i += 4) {  // every 4th sample is plenty at 44.1 kHz
        const int32_t v = s[i];
        acc += (v < 0) ? -v : v;
        count++;
    }
    const uint32_t mean = acc / count;  // 0..32767
    const uint32_t level = mean / 64;   // 0..511, clipped below
    return level > 255 ? 255 : (uint8_t)level;
}

uint8_t glowEnvelope(uint8_t level, uint32_t dtMs, uint16_t& peak, uint8_t& env,
                     uint8_t floor) {
    if (level > peak) {
        peak = level;  // rise instantly
    } else {
        // decay with roughly AGC_PEAK_HALFLIFE_MS half-life
        if (dtMs > 100) dtMs = 100;
        peak -= (uint32_t)peak * dtMs / AGC_PEAK_HALFLIFE_MS;
        if (peak < floor) peak = floor;
    }
    const uint32_t norm = (uint32_t)level * 255 / peak;
    const uint8_t n = norm > 255 ? 255 : (uint8_t)norm;
    if (n > env) {
        env = n;  // instant attack: a loud frame flashes immediately
    } else {
        env = (uint8_t)(((uint16_t)env * 31 + n) / 32);  // release: slow fade
    }
    return env;
}

uint8_t glowLevel(uint8_t env, uint8_t standby) {
    if (env == 255) return 255;  // >>8 math alone tops out at 252
    const uint8_t sq = (uint8_t)((uint16_t)env * env >> 8);  // contrast curve
    return (uint8_t)(standby + ((uint16_t)sq * (255 - standby) >> 8));
}

uint16_t glowHue(uint8_t env) {
    return (uint16_t)(GLOW_HUE_QUIET - ((uint32_t)GLOW_HUE_QUIET * env >> 8));
}

bool waveFired(uint8_t env, uint32_t now, uint32_t& lastMs,
               uint8_t trigger, uint16_t cooldownMs) {
    if (env < trigger) return false;
    if (now - lastMs < cooldownMs) return false;
    lastMs = now;
    return true;
}

// --- frequency bands ---

static BandFilter lowpass(float f0, float q, float fs) {
    const float w0 = 2.0f * 3.14159265f * f0 / fs;
    const float alpha = sinf(w0) / (2.0f * q);
    const float c = cosf(w0);
    const float a0 = 1.0f + alpha;
    return {(1.0f - c) / 2.0f / a0, (1.0f - c) / a0, (1.0f - c) / 2.0f / a0,
            -2.0f * c / a0, (1.0f - alpha) / a0};
}

static BandFilter highpass(float f0, float q, float fs) {
    const float w0 = 2.0f * 3.14159265f * f0 / fs;
    const float alpha = sinf(w0) / (2.0f * q);
    const float c = cosf(w0);
    const float a0 = 1.0f + alpha;
    return {(1.0f + c) / 2.0f / a0, -(1.0f + c) / a0, (1.0f + c) / 2.0f / a0,
            -2.0f * c / a0, (1.0f - alpha) / a0};
}


// stages per band: mid gets 4 (two HP + two LP, steep on both skirts,
// a single HP let the bass leak into the mid group), low and high get 2
static const uint8_t BAND_STAGES[3] = {2, 4, 2};
static const uint8_t BAND_OFFSET[3] = {0, 2, 6};

void bandsInit(BandFilter f[8], float fs) {
    f[0] = lowpass(250.0f, 0.7071f, fs);    // low A
    f[1] = lowpass(250.0f, 0.7071f, fs);    // low B
    f[2] = highpass(250.0f, 0.7071f, fs);   // mid A
    f[3] = highpass(250.0f, 0.7071f, fs);   // mid B
    f[4] = lowpass(2000.0f, 0.7071f, fs);   // mid C
    f[5] = lowpass(2000.0f, 0.7071f, fs);   // mid D
    f[6] = highpass(2000.0f, 0.7071f, fs);  // high A
    f[7] = highpass(2000.0f, 0.7071f, fs);  // high B
}

static float biquadStep(const BandFilter& f, float x, float& x1, float& x2,
                         float& y1, float& y2) {
    const float y = f.b0 * x + f.b1 * x1 + f.b2 * x2 - f.a1 * y1 - f.a2 * y2;
    x2 = x1;
    x1 = x;
    y2 = y1;
    y1 = y;
    return y;
}

// Musical band envelope: time-based attack and release (milliseconds,
// independent of the callback rate), AGC reference rising fast but
// decaying over seconds so verses stay dimmer than choruses.
// Derived from the bench complaint that the instant-attack glow
// envelope read as flickering on per-band content.
static uint8_t bandEnvUpdate(uint8_t level, uint32_t dtMs, uint16_t& peak, uint8_t& env) {
    if (dtMs > 100) dtMs = 100;
    if (level > peak) {
        const uint32_t f = (uint32_t)dtMs * 256 / 50;  // reference rise ~50 ms
        if (f >= 256) peak = level;
        else peak += (uint16_t)((level - peak) * f >> 8);
    } else {
        peak -= (uint32_t)peak * dtMs / BAND_AGC_HALFLIFE_MS;
    }
    if (peak < BAND_AGC_FLOOR) peak = BAND_AGC_FLOOR;  // both branches: rise
    // rounding can leave peak at zero, which divided by nothing
    uint32_t norm = (uint32_t)level * 255 / peak;
    if (norm > 255) norm = 255;
    const int32_t diff = (int32_t)norm - (int32_t)env;
    const uint16_t tau = (diff > 0) ? BAND_ATTACK_MS : BAND_RELEASE_MS;
    uint32_t f = (uint32_t)dtMs * 256 / tau;
    if (f > 256) f = 256;
    env = (uint8_t)(env + (diff * (int32_t)f >> 8));
    return env;
}

void bandsProcess(const int16_t* samples, uint32_t count, uint32_t stride,
                  uint32_t dtMs, BandFilter f[8], BandState st[3]) {
    float acc[3] = {0.0f, 0.0f, 0.0f};
    uint32_t used = 0;
    for (uint32_t i = 0; i < count; i += stride) {
        const float x = samples[i];
        for (int b = 0; b < 3; b++) {
            float y = x;
            for (uint8_t s = 0; s < BAND_STAGES[b]; s++) {
                y = biquadStep(f[BAND_OFFSET[b] + s], y,
                               st[b].s[s].x1, st[b].s[s].x2,
                               st[b].s[s].y1, st[b].s[s].y2);
            }
            acc[b] += (y < 0.0f) ? -y : y;
        }
        used++;
    }
    if (used == 0) return;
    for (int b = 0; b < 3; b++) {
        const uint32_t mean = (uint32_t)(acc[b] / used);
        uint8_t level = (uint8_t)(mean / 64);
        if (mean / 64 > 255) level = 255;
        st[b].env = bandEnvUpdate(level, dtMs, st[b].peak, st[b].env);
    }
}

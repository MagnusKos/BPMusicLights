#include "audio.h"
#include "config.h"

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

uint8_t glowEnvelope(uint8_t level, uint32_t dtMs, uint16_t& peak, uint8_t& env) {
    if (level > peak) {
        peak = level;  // rise instantly
    } else {
        // decay with roughly AGC_PEAK_HALFLIFE_MS half-life
        if (dtMs > 100) dtMs = 100;
        peak -= (uint32_t)peak * dtMs / AGC_PEAK_HALFLIFE_MS;
        if (peak < AGC_FLOOR) peak = AGC_FLOOR;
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

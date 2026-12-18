#pragma once
#include <stdint.h>

// PCM frame energy for the stage-2 glow. Pure C++, host-testable.
// Input is 16-bit little-endian PCM, any channel count, as delivered
// by the A2DP stream reader callback.
uint8_t pcmLevel(const uint8_t* data, uint32_t byteLen);

// Glow envelope with AGC: turns raw frame energy into a display level
// where phone volume does not matter. peak/env are caller-held state
// (pass the same variables every callback). dtMs is time since the
// previous callback. Attack is fast, release slow, the AGC reference
// decays with AGC_PEAK_HALFLIFE_MS and never drops below AGC_FLOOR.
uint8_t glowEnvelope(uint8_t level, uint32_t dtMs, uint16_t& peak, uint8_t& env);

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

#pragma once
#include <stdint.h>

// PCM frame energy for the stage-2 glow. Pure C++, host-testable.
// Input is 16-bit little-endian PCM, any channel count, as delivered
// by the A2DP stream reader callback.
uint8_t pcmLevel(const uint8_t* data, uint32_t byteLen);

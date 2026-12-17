#include "audio.h"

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

// Host-side checks for the color pipeline. No framework on purpose:
// g++ -std=c++17 -Wall -Wextra -Isrc src/colors.cpp test/test_colors.cpp
#include <cstdio>
#include "colors.h"
#include "config.h"
#include "audio.h"

static int failures = 0;
#define CHECK(cond)                                        \
    do {                                                   \
        if (!(cond)) {                                     \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                    \
        }                                                  \
    } while (0)

static bool sameRgb(Rgb a, Rgb b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

int main() {
    // --- pure hues, exact region boundaries ---
    CHECK(sameRgb(hsvToRgb({0, 255, 255}), {255, 0, 0}));      // red
    CHECK(sameRgb(hsvToRgb({120, 255, 255}), {0, 255, 0}));    // green
    CHECK(sameRgb(hsvToRgb({240, 255, 255}), {0, 0, 255}));    // blue
    CHECK(sameRgb(hsvToRgb({60, 255, 255}), {255, 255, 0}));   // yellow
    CHECK(sameRgb(hsvToRgb({300, 255, 255}), {255, 0, 255}));  // magenta
    CHECK(sameRgb(hsvToRgb({180, 255, 255}), {0, 255, 255}));  // cyan

    // --- zero saturation/value ---
    CHECK(sameRgb(hsvToRgb({0, 0, 255}), {255, 255, 255}));    // white
    CHECK(sameRgb(hsvToRgb({123, 200, 0}), {0, 0, 0}));        // black

    // --- sanitizer: violet band must never survive ---
    for (int h = 0; h < 360; h++) {
        Hsv out = sanitize({(uint16_t)h, 255, 255});
        CHECK(out.h < HUE_VIOLET_MIN || out.h >= HUE_VIOLET_MAX);
    }
    // nearest-edge projection
    CHECK(sanitize({270, 255, 255}).h == 235);  // toward dim blue
    CHECK(sanitize({300, 255, 255}).h == 335);  // toward pink

    // --- blue band dimming ---
    CHECK(sanitize({220, 255, 255}).v == (uint8_t)(255 * BLUE_DIM_NUM >> 8));
    CHECK(sanitize({335, 255, 255}).v == 255);  // pink is not dimmed
    CHECK(sanitize({0, 255, 255}).v == 255);    // red is not dimmed

    // --- allowed colors pass through untouched ---
    Hsv in = {12, 200, 180};
    Hsv out = sanitize(in);
    CHECK(out.h == in.h && out.s == in.s && out.v == in.v);

    // --- gamma: endpoints exact, mids darkened, monotonic ---
    CHECK(sameRgb(gammaCorrect({255, 255, 255}), {255, 255, 255}));
    CHECK(sameRgb(gammaCorrect({0, 0, 0}), {0, 0, 0}));
    CHECK(gammaCorrect({128, 128, 128}).r < 128);
    uint8_t prev = 0;
    for (int i = 0; i < 256; i++) {
        uint8_t v = gammaCorrect({(uint8_t)i, 0, 0}).r;
        CHECK(v >= prev);
        prev = v;
    }

    // --- dim: linear, after gamma, channel ratios preserved ---
    // Regression for the bench bug: warm white dimmed to 24/255 used to
    // come out as pure red (1,0,0) because dimming hit the value domain
    // before the gamma table. It must dim all channels together.
    CHECK(sameRgb(dim({0, 0, 0}, 200), {0, 0, 0}));
    CHECK(sameRgb(dim({255, 255, 255}, 255), {255, 255, 255}));
    CHECK(sameRgb(dim({240, 240, 240}, 128), {120, 120, 120}));
    CHECK(sameRgb(dim({240, 120, 60}, 128), {120, 60, 30}));
    CHECK(sameRgb(dim({39, 30, 20}, 24), {3, 2, 1}));
    CHECK(dim({39, 30, 20}, 24).g > 0);  // the old bug gave g == 0
    CHECK(sameRgb(dim({255, 255, 255}, 1), {0, 0, 0}));

    // --- palette must not contain forbidden hues ---
    for (int i = 0; i < PALETTE_SIZE; i++) {
        CHECK(PALETTE[i].h < HUE_VIOLET_MIN || PALETTE[i].h >= HUE_VIOLET_MAX);
    }

    // --- pcmLevel: silence, scaling, clipping, negatives, degenerate input ---
    uint16_t zeros[64] = {0};
    CHECK(pcmLevel((const uint8_t*)zeros, sizeof(zeros)) == 0);

    uint16_t loud[64];
    for (auto& v : loud) v = 32767;
    CHECK(pcmLevel((const uint8_t*)loud, sizeof(loud)) == 255);   // clipped

    uint16_t mid[64];
    for (auto& v : mid) v = 6400;
    CHECK(pcmLevel((const uint8_t*)mid, sizeof(mid)) == 100);     // 6400/64

    uint16_t neg[64];
    for (auto& v : neg) v = (uint16_t)-3200;
    CHECK(pcmLevel((const uint8_t*)neg, sizeof(neg)) == 50);      // magnitude only

    CHECK(pcmLevel(nullptr, 0) == 0);
    CHECK(pcmLevel((const uint8_t*)zeros, 1) == 0);               // < 2 bytes

    // stride: samples at indices 0,4,8... are the ones counted
    uint16_t one[4] = {32767, 0, 0, 0};
    CHECK(pcmLevel((const uint8_t*)one, sizeof(one)) == 255);
    uint16_t off[4] = {0, 32767, 0, 0};
    CHECK(pcmLevel((const uint8_t*)off, sizeof(off)) == 0);       // not sampled

    // odd byte length: whole samples only
    CHECK(pcmLevel((const uint8_t*)one, 7) == 255);

    if (failures == 0) {
        printf("all checks passed\n");
        return 0;
    }
    printf("%d checks failed\n", failures);
    return 1;
}

// SPDX-FileCopyrightText: 2026 The BPMusicLights Authors
// SPDX-License-Identifier: MPL-2.0
// Host-side checks for the color pipeline. No framework on purpose:
// g++ -std=c++17 -Wall -Wextra -Isrc src/colors.cpp test/test_colors.cpp
#include <cstdio>
#include <cmath>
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
    setXmasPalette(false);      // classic policy for the assertions below
    setCalibration(255, 255, 255);  // identity gains, independent of config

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

    // --- sanitize in classic mode: authored colors pass untouched ---
    for (int h = 0; h < 360; h++) {
        Hsv out = sanitize({(uint16_t)h, 200, 180});
        CHECK(out.h == h && out.s == 200 && out.v == 180);  // identity
    }
    CHECK(sanitize({270, 255, 255}).v == 255);  // no violet projection
    CHECK(sanitize({220, 255, 255}).v == 255);  // no blue dimming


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

    // --- glow envelope: AGC, attack/release ---
    uint16_t gPeak = AGC_FLOOR;
    uint8_t gEnv = 0;
    // silence stays silent
    for (int i = 0; i < 50; i++) glowEnvelope(0, 20, gPeak, gEnv);
    CHECK(gEnv == 0);
    CHECK(gPeak == AGC_FLOOR);  // never decays below the floor
    // low phone volume still blinks full: sustained energy above the floor
    gPeak = AGC_FLOOR; gEnv = 0;
    for (int i = 0; i < 20; i++) glowEnvelope(70, 20, gPeak, gEnv);
    CHECK(gEnv > 240);  // the "needed full phone volume" regression
    // loud reaches full
    gPeak = AGC_FLOOR; gEnv = 0;
    for (int i = 0; i < 10; i++) glowEnvelope(255, 20, gPeak, gEnv);
    CHECK(gEnv >= 250);
    // attack is instant: one loud callback flashes to full
    gPeak = AGC_FLOOR; gEnv = 0;
    glowEnvelope(255, 20, gPeak, gEnv);
    CHECK(gEnv == 255);
    // release is slow: one quiet callback steps the envelope down only a little
    const uint8_t before = gEnv;
    glowEnvelope(10, 20, gPeak, gEnv);
    CHECK(gEnv < before && gEnv > before - 20);
    // sustained quiet content (below the floor) stays dim
    gPeak = AGC_FLOOR; gEnv = 0;
    for (int i = 0; i < 100; i++) glowEnvelope(20, 20, gPeak, gEnv);
    CHECK(gEnv < 100);

    // --- glow curve: squared contrast ---
    CHECK(glowLevel(0, 30) == 30);            // silence = standby
    CHECK(glowLevel(255, 30) == 255);         // full envelope = full glow
    CHECK(glowLevel(128, 30) == 86);          // 30 + (64 * 225 >> 8)
    CHECK(glowLevel(255, 0) == 255);
    CHECK(glowLevel(64, 30) == 30 + (16 * 225 >> 8));  // 64^2>>8 = 16
    int prevGlow = -1;
    for (int e = 0; e <= 255; e += 8) {
        const int l = glowLevel((uint8_t)e, 30);
        CHECK(l >= prevGlow);  // monotonic
        prevGlow = l;
    }

    // --- glow hue ramp: green (quiet) -> gold -> red (loud) ---
    CHECK(glowHue(0) == GLOW_HUE_QUIET);   // silence: green end
    CHECK(glowHue(255) <= 1);              // full blast: red (>>8 leaves <=1)
    CHECK(glowHue(128) == 65);             // halfway: yellow
    CHECK(glowHue(64) == 98);              // 130 - 130*64>>8
    uint16_t prevHue = 999;
    for (int e = 0; e <= 255; e += 8) {
        const uint16_t h = glowHue((uint8_t)e);
        CHECK(h <= prevHue);               // hue only falls as it gets louder
        CHECK(h <= GLOW_HUE_QUIET);        // and never leaves the ramp
        prevHue = h;
    }

    // --- waveFired: loud-wave trigger with cooldown ---
    uint32_t wl = 0;
    CHECK(waveFired(100, 1000, wl, 200, 350) == false);  // below trigger
    CHECK(wl == 0);                                       // state untouched
    CHECK(waveFired(200, 1000, wl, 200, 350) == true);    // at trigger, fires
    CHECK(wl == 1000);
    CHECK(waveFired(255, 1100, wl, 200, 350) == false);   // within cooldown
    CHECK(wl == 1000);
    CHECK(waveFired(255, 1349, wl, 200, 350) == false);   // 1 ms short
    CHECK(waveFired(255, 1350, wl, 200, 350) == true);    // exactly cooldown
    CHECK(wl == 1350);
    CHECK(waveFired(0, 5000, wl, 200, 350) == false);     // silence never fires
    CHECK(waveFired(199, 5000, wl, 200, 350) == false);   // one below trigger
    CHECK(wl == 1350);                                    // still untouched

    // --- levelColor: intensity after gamma; dying pixels never turn pure red ---
    // Regression for the standby bug: warm white dimmed via Hsv v=45
    // came out of the gamma table as (3,2,2) and the master dimmer as
    // pure red (1,0,0). Rendered through levelColor it must stay warm
    // white at every level.
    Rgb st = levelColor(PALETTE[0], 45, 120);
    CHECK(st.g > 0 && st.b > 0);                  // not single-channel red
    CHECK(st.r <= st.g * 2);                      // channels comparable
    Rgb full = levelColor(PALETTE[0], 255, 255);
    CHECK(full.r == 255 && full.g > 150 && full.b > 100);  // exact passthrough
    Rgb black = levelColor(PALETTE[0], 0, 120);
    CHECK(black.r == 0 && black.g == 0 && black.b == 0);
    // a mid level with full master keeps the warm-white channel ratios
    Rgb half = levelColor(PALETTE[0], 128, 255);
    CHECK(half.g > 0 && half.b > 0 && half.r > half.g && half.g > half.b);

    // standby is amber, unmistakably warm even at dim levels
    Rgb amber = levelColor(STANDBY_COLOR, 45, 120);
    CHECK(amber.r > amber.g && amber.g > amber.b && amber.b > 0);

    // dying twinkles: colors at decay level 30 must keep every channel.
    // Via the HSV value the gamma floor ate pink down to (1,0,0).
    Rgb pinkLow = levelColor(PALETTE[5], 30, 255);
    CHECK(pinkLow.g > 0 && pinkLow.b > 0);
    Rgb warmLow = levelColor(PALETTE[0], 30, 255);
    CHECK(warmLow.g > 0 && warmLow.b > 0);
    Rgb goldLow = levelColor(PALETTE[3], 30, 255);
    CHECK(goldLow.g > 0 && goldLow.b >= 0 && goldLow.r > 0);

    // --- xmas palette mode: only the red-orange-yellow-green arc ---
    setXmasPalette(true);
    for (int h = 0; h < 360; h++) {
        Hsv out = sanitize({(uint16_t)h, 200, 200});
        CHECK(out.h <= HUE_XMAS_MAX);  // every hue lands in the arc
    }
    CHECK(sanitize({171, 255, 255}).h == HUE_XMAS_MAX);  // just past green
    CHECK(sanitize({260, 255, 255}).h == HUE_XMAS_MAX);  // blue -> green edge
    CHECK(sanitize({210, 255, 255}).h == HUE_XMAS_MAX);  // blue -> green edge
    CHECK(sanitize({261, 255, 255}).h == HUE_XMAS_MAX);  // 91 vs 99: still green side
    CHECK(sanitize({300, 255, 255}).h == 0);             // 130 vs 60: red side
    CHECK(sanitize({345, 255, 255}).h == 0);             // pink -> red
    CHECK(sanitize({359, 255, 255}).h == 0);
    CHECK(sanitize({100, 255, 255}).h == 100);            // green untouched
    CHECK(sanitize({35, 60, 255}).h == 35);               // warm white untouched
    for (int i = 0; i < PALETTE_XMAS_SIZE; i++) {
        CHECK(PALETTE_XMAS[i].h <= HUE_XMAS_MAX);         // palette stays in arc
    }
    Rgb amberX = levelColor(STANDBY_COLOR, 45, 120);     // standby unaffected
    CHECK(amberX.r > amberX.g && amberX.g > amberX.b && amberX.b > 0);
    setXmasPalette(false);  // leave classic mode for future additions

    // --- channel calibration: the string's die balance ---
    setCalibration(255, 255, 255);
    Rgb id = levelColor({0, 0, 255}, 255, 255);          // white
    CHECK(id.r == 255 && id.g == 255 && id.b == 255);    // identity exact
    setCalibration(255, 128, 64);
    Rgb scaled = levelColor({0, 0, 255}, 255, 255);
    CHECK(scaled.r == 255 && scaled.g == 127 && scaled.b == 63);
    Rgb redC = levelColor({0, 255, 255}, 255, 255);      // pure red
    CHECK(redC.r == 255);                                // gains keep red intact
    setCalibration(0, 0, 0);
    Rgb dark = levelColor({0, 0, 255}, 255, 255);
    CHECK(dark.r == 0 && dark.g == 0 && dark.b == 0);    // full kill
    setCalibration(255, 255, 255);                       // restore identity
    Rgb back = levelColor({0, 0, 255}, 255, 255);
    CHECK(back.r == 255 && back.g == 255 && back.b == 255);

    // --- black level: per-channel glow-onset cut ---
    setBlackLevel(0, 0, 0);
    Rgb bl0 = levelColor({0, 0, 255}, 255, 255);         // zero cuts: identity
    CHECK(bl0.r == 255 && bl0.g == 255 && bl0.b == 255);
    setBlackLevel(16, 8, 4);
    Rgb blCut = levelColor({0, 0, 255}, 255, 255);       // white
    CHECK(blCut.r == 255 && blCut.g == 255 && blCut.b == 255);  // above cuts: intact
    Rgb blDim = levelColor({0, 0, 255}, 4, 255);         // near-black white
    CHECK(blDim.r == 0 && blDim.g == 0 && blDim.b == 0);         // all under cut
    Rgb blMid = levelColor({0, 0, 255}, 6, 255);
    CHECK(sameRgb(blMid, {0, 0, 0}));  // ride rule: white dies with its green
    // the low-gold red-glow case: (7,4,0) with RED cut 8 dies to black
    setCalibration(255, 255, 255);
    Rgb goldBottom = levelColor(PALETTE_XMAS[2], 12, 255);
    CHECK(goldBottom.r == 0 || goldBottom.r > 8);  // red either cut or above
    setBlackLevel(0, 0, 0);                              // restore
    setCalibration(CAL_R, CAL_G, CAL_B);                 // restore user config

    // --- ride rule: a color with material green dies with its green ---
    setCalibration(CAL_R, CAL_G, CAL_B);
    setBlackLevel(0, 2, 0);
    const Hsv MAGENTA = {300, 170, 170};  // classic cycle sweep: trace green
    for (int L = 1; L <= 40; L++) {
        Rgb gold = levelColor(PALETTE_XMAS[2], (uint8_t)L, 120);
        CHECK(gold.g > 0 || (gold.r == 0 && gold.b == 0));  // never mono-red
        Rgb warm = levelColor(PALETTE[0], (uint8_t)L, 120);
        CHECK(warm.g > 0 || (warm.r == 0 && warm.b == 0));  // never mono
        Rgb amber = levelColor(STANDBY_COLOR, (uint8_t)L, 120);
        CHECK(amber.g > 0 || (amber.r == 0 && amber.b == 0));
    }
    // gold dies as gold: the death frame keeps red AND green
    Rgb goldDeath = levelColor(PALETTE_XMAS[2], 14, 120);
    CHECK(goldDeath.r > 0 && goldDeath.g > 0);
    // pure red is exempt: its own cut governs, no green to ride
    Rgb redLow = levelColor({0, 255, 255}, 5, 120);
    CHECK(redLow.r > 0 && redLow.g == 0 && redLow.b == 0);
    // trace-green colors are exempt: magenta keeps fading on red+blue
    Rgb magLow = levelColor(MAGENTA, 20, 120);
    CHECK(magLow.g == 0 && (magLow.r > 0 || magLow.b > 0));
    setBlackLevel(0, 0, 0);                              // restore

    // --- band filters: synthetic tones land in their own band ---
    BandFilter tbf[8];
    BandState tbs[3] = {};
    bandsInit(tbf, 44100.0f);
    const float PI_ = 3.14159265f;
    // feed `secs` of a pure tone, 128-sample frames like SBC, 3 ms apart
    auto feed = [&](float freq, float secs, uint32_t stride) {
        for (uint32_t t = 0; t < (uint32_t)(44100.0f * secs); t += 128) {
            int16_t buf[256];
            for (uint32_t i = 0; i < 128; i++) {
                const int16_t v = (int16_t)(20000.0f * sinf(2.0f * PI_ * freq * (t + i) / 44100.0f));
                buf[i * stride] = v;
                if (stride == 2) buf[i * stride + 1] = 0;  // right channel silent
            }
            bandsProcess(buf, 128 * stride, stride, 3, tbf, tbs);
        }
    };
    // 100 Hz tone: the low band fires, mid and high stay down
    feed(100.0f, 0.5f, 1);
    CHECK(tbs[0].env > 150);
    CHECK(tbs[1].env < 60);
    CHECK(tbs[2].env < 60);
    // 1 kHz tone: the mid band takes over
    feed(1000.0f, 0.5f, 1);
    CHECK(tbs[1].env > 150);
    CHECK(tbs[0].env < 100);  // decaying from before
    CHECK(tbs[2].env < 60);
    // 8 kHz tone: the high band
    feed(8000.0f, 0.5f, 1);
    CHECK(tbs[2].env > 150);
    CHECK(tbs[1].env < 100);
    // stereo stride: left channel carries a 60 Hz tone, right is silent
    BandFilter sbf[8];
    BandState sbs[3] = {};
    bandsInit(sbf, 44100.0f);
    for (uint32_t t = 0; t < 22050; t += 128) {
        int16_t buf[256];
        for (uint32_t i = 0; i < 128; i++) {
            buf[2 * i] = (int16_t)(20000.0f * sinf(2.0f * PI_ * 60.0f * (t + i) / 44100.0f));
            buf[2 * i + 1] = 0;
        }
        bandsProcess(buf, 256, 2, 3, sbf, sbs);
    }
    CHECK(sbs[0].env > 150);
    CHECK(sbs[1].env < 60);
    CHECK(sbs[2].env < 60);
    // edge: empty block does nothing (no division by zero)
    bandsProcess(nullptr, 0, 2, 3, sbf, sbs);
    CHECK(sbs[0].env > 150);  // untouched
    // silence decays everything
    int16_t szeros[128] = {0};
    for (int i = 0; i < 400; i++) bandsProcess(szeros, 128, 1, 3, sbf, sbs);
    CHECK(sbs[0].env < 60);

    // --- calibratedColor: raw channel colors through gamma/dim/cal ---
    Rgb cr = calibratedColor({255, 0, 0}, 255, 255, true);
    CHECK(cr.r == 255 && cr.g == 0 && cr.b == 0);        // identity keeps channels
    setCalibration(255, 128, 64);
    Rgb cw = calibratedColor({255, 255, 255}, 255, 255, true);
    CHECK(cw.r == 255 && cw.g == 127 && cw.b == 63);     // gains applied, no hue policy
    setCalibration(0, 0, 0);
    Rgb ck = calibratedColor({255, 255, 255}, 255, 255, true);
    CHECK(ck.r == 0 && ck.g == 0 && ck.b == 0);
    setCalibration(255, 255, 255);                       // restore

    // --- calibratedColor with a level: the floor probe path ---
    setBlackLevel(16, 8, 4);
    Rgb pw = calibratedColor({255, 255, 255}, 6, 255, true);
    CHECK(sameRgb(pw, {0, 0, 5}));              // cut path matches levelColor
    Rgb pr = calibratedColor({255, 0, 0}, 6, 255, true);
    CHECK(sameRgb(pr, {0, 0, 0}));              // red under its cut dies
    Rgb pg = calibratedColor({0, 255, 0}, 6, 255, true);
    CHECK(sameRgb(pg, {0, 0, 0}));              // green under its cut dies
    Rgb pb = calibratedColor({0, 0, 255}, 6, 255, true);
    CHECK(sameRgb(pb, {0, 0, 5}));              // blue above its cut survives
    Rgb pn = calibratedColor({255, 255, 255}, 128, 255, false);
    CHECK(sameRgb(pn, {127, 127, 127}));        // gamma-off path
    Rgb pm = calibratedColor({255, 255, 255}, 255, 128, true);
    CHECK(sameRgb(pm, {127, 127, 127}));        // master composes with level
    setBlackLevel(0, 0, 0);                     // restore
    setCalibration(CAL_R, CAL_G, CAL_B);        // restore user config

    if (failures == 0) {
        printf("all checks passed\n");
        return 0;
    }
    printf("%d checks failed\n", failures);
    return 1;
}

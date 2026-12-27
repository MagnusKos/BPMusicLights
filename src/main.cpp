// SPDX-FileCopyrightText: 2026 The BPMusicLights Authors
// SPDX-License-Identifier: MPL-2.0
#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include <BluetoothA2DPSink.h>
#include "esp_bt.h"
#include "esp32-hal-bt.h"
#include "config.h"
#include "colors.h"
#include "audio.h"

// Bench patterns (diag, ramp, floor, cal) and their tuning keys ('c',
// 'o', 'k') compile only in the bench build (pio run -e
// esp32dev-bench). The release build cycles the real patterns only.
enum Pattern {
#ifdef BPML_BENCH
    P_DIAG, P_RAMP, P_FLOOR, P_CAL,
#endif
    P_STATIC, P_TWINKLE, P_CHASE, P_CYCLE, P_COUNT };
const char* const PATTERN_NAMES[P_COUNT] = {
#ifdef BPML_BENCH
    "diag", "ramp", "floor", "cal",
#endif
    "static", "twinkle", "chase", "cycle"};

// Audio patterns: active while a phone is connected and audio flows.
// Separate set from the disconnected patterns; 'p' cycles whichever
// set is currently live.
enum AudioPattern { AP_GLOW, AP_BRIGHT, AP_COLOR, AP_WAVES, AP_STRIPES, AP_BANDS, AP_COUNT };
const char* const AUDIO_PATTERN_NAMES[AP_COUNT] = {"glow", "bright", "color", "waves", "stripes", "bands"};
static int audioPattern = AP_GLOW;

// Waves pattern state: current palette color and last step time.
static int waveIdx = 0;
static uint32_t lastWaveMs = 0;

// Stripes pattern state: rotation offset and last step time.
static int stripeOffset = 0;
static uint32_t lastShiftMs = 0;

static Adafruit_NeoPixel* strip = nullptr;
static int pattern = P_STATIC;
static uint8_t brightness = DEFAULT_BRIGHTNESS;
static bool gammaOn = true;
static int orderIdx = 0;  // RGB to start; run DIAG and press 'o' until p0 is red
static bool khz400 = LED_KHZ400_DEFAULT;

#ifdef BPML_BENCH
// Live channel calibration state (see 'c' key). When a channel is
// selected, +/- adjust its gain instead of brightness.
static uint8_t calR = CAL_R, calG = CAL_G, calB = CAL_B;
static uint8_t blackR = BLACK_R, blackG = BLACK_G, blackB = BLACK_B;
static int calChannel = -1;  // -1 none, 0..2 gains R/G/B, 3..5 cuts R/G/B
#endif

static const uint8_t ORDERS[] = {NEO_RGB, NEO_GRB, NEO_RBG, NEO_BRG, NEO_GBR, NEO_BGR};
static const char* const ORDER_NAMES[] = {"RGB", "GRB", "RBG", "BRG", "GBR", "BGR"};

// Twinkle pixel: full-intensity color plus a decaying level. The decay
// must live in the level (post-gamma), never in the HSV value: dying
// pixels whose v sinks through the gamma table's floor lose their
// smaller channels first and flash red.
struct Tw {
    Hsv color;
    uint8_t level;
};
static Tw px[LED_COUNT];

// Arduino core 4.4's initArduino() frees Classic Bluetooth memory at boot
// unless btClassicInUse() says otherwise (libraries are supposed to set it
// via constructor; ESP32-A2DP v1.8.12 does not, it predates this core).
// Without this override the A2DP sink dies silently: controller never comes
// up, no visible error, phones see nothing on discovery.
bool btClassicInUse(void) { return true; }

static BluetoothA2DPSink a2dp;

// Frequency bands (IIR) for the bands pattern. State lives in the BT
// task (bandsProcess runs in the reader callback); only the display
// envelopes cross to the render loop.
static BandFilter bandF[8];
static BandState bandSt[3];
static volatile uint8_t bandEnv[3] = {0, 0, 0};

// Pairing gate (numeric comparison): set when a phone requests pairing,
// cleared when the 'y' key accepts it.
static volatile bool pairingPending = false;

static void onPinCodeRequest(int code) {
    pairingPending = true;
    Serial.printf("pairing: request from phone, code %06d\n", code);
    Serial.println("pairing: send 'y' to accept; ignoring lets the phone time out");
}

// Written by the BT task, read by the render loop. Aligned byte writes
// are atomic on the ESP32, no locking needed for this use.
static volatile uint8_t audioLevel = 0;    // display envelope, 0..255
static volatile uint32_t lastAudioMs = 0;  // last frame arrival time
static uint16_t audioPeak = AGC_FLOOR;     // AGC reference (BT task only)
static uint32_t lastAudioCb = 0;

static void audioReader(const uint8_t* data, uint32_t len) {
    const uint8_t level = pcmLevel(data, len);
    const uint32_t now = millis();
    uint32_t dt = now - lastAudioCb;
    lastAudioCb = now;
    audioLevel = glowEnvelope(level, dt, audioPeak, (uint8_t&)audioLevel);
    bandsProcess((const int16_t*)data, len / 2, 2, dt, bandF, bandSt);  // left channel
    for (int b = 0; b < 3; b++) bandEnv[b] = bandSt[b].env;
    lastAudioMs = now;
}

static void rebuildStrip() {
    delete strip;
    strip = new Adafruit_NeoPixel(LED_COUNT, LED_PIN,
                                   ORDERS[orderIdx] + (khz400 ? NEO_KHZ400 : 0));
    strip->begin();
    strip->show();
}

static void printState() {
    Serial.printf("pattern=%s audio=%s bt=%s xmas=%s order=%s speed=%skHz gamma=%s brightness=%d/255\n",
                  PATTERN_NAMES[pattern], AUDIO_PATTERN_NAMES[audioPattern],
                  a2dp.is_connected() ? "on" : "off",
                  xmasPalette() ? "on" : "off", ORDER_NAMES[orderIdx],
                  khz400 ? "400" : "800", gammaOn ? "on" : "off", brightness);
}

static void printHelp() {
#ifdef BPML_BENCH
    Serial.println("keys: p next pattern | +/- brightness or cal | g gamma | o color order | k 400/800kHz | b bt status | y accept pairing | x xmas palette | c cal channel | ? help");
#else
    Serial.println("keys: p next pattern | +/- brightness | g gamma | b bt status | y accept pairing | x xmas palette | ? help");
#endif
}

#ifdef BPML_BENCH
static void printCal() {
    if (pattern == P_FLOOR) {
        static const char* const CUT[4] = {"none", "R cut", "G cut", "B cut"};
        const int idx = calChannel < 0 ? 0 : calChannel - 2;
        Serial.printf("black: R=%d G=%d B=%d (adjusting %s; save these as BLACK_* in config.h)\n",
                      blackR, blackG, blackB, CUT[idx]);
        return;
    }
    static const char* const CH[7] = {"none",  "R gain", "G gain", "B gain",
                                      "R cut", "G cut",  "B cut"};
    Serial.printf("cal: R=%d G=%d B=%d  black R=%d G=%d B=%d (adjusting %s)\n",
                  calR, calG, calB, blackR, blackG, blackB, CH[calChannel + 1]);
}
#endif

// Runtime Bluetooth diagnostics: the Arduino core compiles IDF logging
// down to errors-only, so the stack's own progress messages are invisible.
// This prints the facts we can query directly.
static void printBTStatus() {
    const char* names[] = {"UNINITIALIZED", "INITIALIZED", "ENABLED"};
    const int st = (int)esp_bluedroid_get_status();
    char macStr[18] = "unavailable";  // NULL once crashed the board: real clue
    const uint8_t* mac = esp_bt_dev_get_address();
    if (mac) {
        snprintf(macStr, sizeof(macStr), "%02X:%02X:%02X:%02X:%02X:%02X",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    }
    Serial.printf("bt: controller=%s bluedroid=%s mac=%s connected=%s heap=%u\n",
                  btStarted() ? "started" : "stopped",
                  (st >= 0 && st <= 2) ? names[st] : "?", macStr,
                  a2dp.is_connected() ? "yes" : "no", ESP.getFreeHeap());
}

static void setPixel(int i, Hsv c) {
    // Same pipeline as everything else, at full level
    Rgb rgb = levelColor(c, 255, brightness, gammaOn);
    strip->setPixelColor(i, rgb.r, rgb.g, rgb.b);
}

static void setPixelRaw(int i, uint8_t r, uint8_t g, uint8_t b) {
    strip->setPixelColor(i, r, g, b);
}

// Active palette: xmas mode drops the blue and pink entries.
static const Hsv* activePalette() {
    return xmasPalette() ? PALETTE_XMAS : PALETTE;
}
static int activePaletteSize() {
    return xmasPalette() ? PALETTE_XMAS_SIZE : PALETTE_SIZE;
}

static void clearAll() {
    for (int i = 0; i < LED_COUNT; i++) setPixelRaw(i, 0, 0, 0);
}

// --- patterns (disconnected state) ---

#ifdef BPML_BENCH  // bench patterns: diag, ramp, floor, cal
static void renderDiag() {
    // Raw channel test, bypasses gamma/policy/brightness on purpose.
    clearAll();
    setPixelRaw(0, 255, 0, 0);     // must show RED
    setPixelRaw(1, 0, 255, 0);     // must show GREEN
    setPixelRaw(2, 0, 0, 255);     // must show BLUE
    setPixelRaw(3, 255, 255, 255);
    setPixelRaw(4, 128, 128, 128);
}

static void renderRamp() {
    // Grayscale ramp 0..255 across the strip, eyeball gamma with 'g'.
    for (int i = 0; i < LED_COUNT; i++) {
        uint8_t v = (uint8_t)((uint32_t)i * 255 / (LED_COUNT - 1));
        if (gammaOn) v = gammaCorrect({v, v, v}).r;
        setPixelRaw(i, v, v, v);
    }
}

// Black-level calibration: the symptom itself, replayed. The whole
// strip fades gold to black in a loop; the exponential decay slows as
// it falls, dwelling exactly in the low levels the cut affects.
// p0/p1/p2 are pure R/G/B at the same fading level, so each channel's
// own death is visible. 'c' cycles the three CUTS only, '+/-' adjust:
// the green cut sets where warm colors die (the ride rule makes the
// fade sink gold -> black with no red flash), the red and blue cuts
// only trim the pure probes. The printed values are exactly what to
// save as BLACK_R/G/B in config.h.
static const Hsv FLOOR_COLOR = {36, 150, 255};  // gold: the symptom color
static uint16_t floorLevel = 0;   // fade level, 8 fractional bits
static uint8_t floorHold = 1;     // dark frames left before restart

static void renderFloor() {
    if (floorHold > 0) {
        if (--floorHold == 0) floorLevel = (uint16_t)FLOOR_FADE_START << 8;
    } else {
        floorLevel = (uint16_t)(floorLevel - ((uint32_t)floorLevel * FLOOR_FADE_RATE >> 8));
        if (floorLevel < (1 << 8)) {  // below display level 1: pause dark
            floorLevel = 0;
            floorHold = FLOOR_HOLD_FRAMES;
        }
    }
    const uint8_t level = (uint8_t)(floorLevel >> 8);
    Rgb rgb = levelColor(FLOOR_COLOR, level, brightness, gammaOn);
    for (int i = 3; i < LED_COUNT; i++) strip->setPixelColor(i, rgb.r, rgb.g, rgb.b);
    static const Rgb PROBE[3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}};
    for (int i = 0; i < 3; i++) {  // pure channels, no hue policy
        Rgb p = calibratedColor(PROBE[i], level, brightness, gammaOn);
        strip->setPixelColor(i, p.r, p.g, p.b);
    }
}

// Calibration screen: four segments (R, G, B, white) through the
// calibrated pipeline, a stable reference for the 'c' / '+/-' tuning
// that needs no phone. Adjust until R, G and B look equally bright.
static void renderCal() {
    const int seg = LED_COUNT / 4;
    for (int i = 0; i < LED_COUNT; i++) {
        Rgb c;
        if (i < seg)         c = {255, 0, 0};
        else if (i < 2 * seg) c = {0, 255, 0};
        else if (i < 3 * seg) c = {0, 0, 255};
        else                  c = {255, 255, 255};
        Rgb out = calibratedColor(c, 255, brightness, gammaOn);
        strip->setPixelColor(i, out.r, out.g, out.b);
    }
}
#endif  // bench patterns

static void renderStatic() {
    for (int i = 0; i < LED_COUNT; i++) setPixel(i, activePalette()[0]);
}

static void renderTwinkle() {
    for (int i = 0; i < LED_COUNT; i++) {
        if (px[i].level > 4) px[i].level = (uint8_t)(px[i].level * 250 >> 8);
        else px[i].level = 0;
        Rgb rgb = levelColor(px[i].color, px[i].level, brightness, gammaOn);
        strip->setPixelColor(i, rgb.r, rgb.g, rgb.b);
    }
    // a few relights per second on average
    if (random(100) < 30) {
        px[random(LED_COUNT)] = {activePalette()[random(activePaletteSize())],
                                 (uint8_t)(140 + random(116))};
    }
}

static void renderChase(uint32_t now) {
    clearAll();
    const int TAIL = 12;
    const int head = (int)(now / 70) % (LED_COUNT + TAIL);
    Hsv c = activePalette()[(now / 3000) % activePaletteSize()];
    for (int t = 0; t < TAIL; t++) {
        const int idx = head - t;
        if (idx < 0 || idx >= LED_COUNT) continue;
        Rgb rgb = levelColor(c, (uint8_t)(255 - t * 255 / TAIL), brightness, gammaOn);
        strip->setPixelColor(idx, rgb.r, rgb.g, rgb.b);
    }
}

static void renderCycle(uint32_t now) {
    for (int i = 0; i < LED_COUNT; i++) {
        Hsv c;
        c.h = (uint16_t)((now / 25 + i * 7) % 360);
        c.s = 170;
        c.v = 170;
        setPixel(i, c);  // full wheel in classic mode, arc via sanitize in xmas
    }
}

// --- connected state ---

// One color across the strip at a perceptual level.
static void renderSolid(Hsv color, uint8_t level) {
    Rgb rgb = levelColor(color, level, brightness, gammaOn);
    for (int i = 0; i < LED_COUNT; i++) strip->setPixelColor(i, rgb.r, rgb.g, rgb.b);
}

static void renderStandby() { renderSolid(STANDBY_COLOR, STANDBY_LEVEL); }

// Audio pattern: combined amplitude effect. Hue follows the envelope
// (green at quiet -> gold -> red at loudest), brightness follows it too
// through the squared contrast curve.
static void renderGlow() {
    const uint8_t env = audioLevel;
    Hsv c;
    c.h = glowHue(env);
    c.s = GLOW_SAT;
    c.v = 255;
    renderSolid(c, glowLevel(env, STANDBY_LEVEL));
}

// Audio pattern: brightness only, fixed amber (the classic glow).
static void renderBright() {
    renderSolid(STANDBY_COLOR, glowLevel(audioLevel, STANDBY_LEVEL));
}

// Audio pattern: hue only, fixed level ("just color").
static void renderColorOnly() {
    Hsv c;
    c.h = glowHue(audioLevel);
    c.s = GLOW_SAT;
    c.v = 255;
    renderSolid(c, COLOR_LEVEL);
}

// Audio pattern: a static color that steps to the next palette entry
// on each loud wave.
static void renderWaves(uint32_t now) {
    if (waveFired(audioLevel, now, lastWaveMs, WAVES_TRIGGER, WAVES_COOLDOWN_MS)) {
        waveIdx = (waveIdx + 1) % activePaletteSize();
    }
    renderSolid(activePalette()[waveIdx], WAVES_LEVEL);
}

// Audio pattern: the strip striped in palette colors (123123...),
// loud waves rotate the whole stripe pattern (231231...).
static void renderStripes(uint32_t now) {
    const Hsv* pal = activePalette();
    const int n = activePaletteSize();
    if (waveFired(audioLevel, now, lastShiftMs, STRIPE_TRIGGER, STRIPE_COOLDOWN_MS)) {
        stripeOffset = (stripeOffset + 1) % n;
    }
    for (int i = 0; i < LED_COUNT; i++) {
        Rgb rgb = levelColor(pal[(i + stripeOffset) % n], STRIPE_LEVEL, brightness, gammaOn);
        strip->setPixelColor(i, rgb.r, rgb.g, rgb.b);
    }
}

// Audio pattern: three pixel groups, one per frequency band. Low is
// red, mid gold (green in classic mode), high green (blue in classic).
static const Hsv BAND_COLORS[2][3] = {
    {{0, 255, 255}, {36, 150, 255}, {130, 200, 255}},   // xmas: red, gold, green
    {{0, 255, 255}, {130, 200, 255}, {240, 255, 255}},  // classic: red, green, blue
};

static void renderBands() {
    const int g1 = 17, g2 = 34;  // 17 / 17 / 16 pixels
    const Hsv* cols = BAND_COLORS[xmasPalette() ? 0 : 1];
    for (int i = 0; i < LED_COUNT; i++) {
        const int b = i < g1 ? 0 : (i < g2 ? 1 : 2);
        Rgb rgb = levelColor(cols[b], glowLevel(bandEnv[b], BAND_DARK),
                             brightness, gammaOn);
        strip->setPixelColor(i, rgb.r, rgb.g, rgb.b);
    }
}

// --- control ---

static void selectPattern(int p) {
    pattern = p;
    if (pattern == P_TWINKLE) {
        for (auto& p : px) p.level = 0;
    }
    printState();
#ifdef BPML_BENCH
    if (pattern == P_RAMP) {
        Serial.println("RAMP: raw grayscale, ignores brightness; 'g' toggles gamma.");
    }
    if (pattern == P_FLOOR) {
        calChannel = -1;   // gains never apply here; start the cycle clean
        floorLevel = 0;    // restart the fade from the top
        floorHold = 1;
        Serial.println("FLOOR: gold fades to black in a loop; p0/p1/p2 = R/G/B probes.");
        Serial.println("Watch the fade: it should sink gold -> black, no lingering dot.");
        Serial.println("'c' picks a cut, +/- adjusts: G sets where warm colors die;");
        Serial.println("R/B only trim the pure probes. Tune at the brightness you run.");
    }
    if (pattern == P_CAL) {
        Serial.println("CAL: R|G|B|white segments, through the channel calibration.");
        Serial.println("Tune G and B until the WHITE segment is neutral (no tint).");
        Serial.println("R/G/B segments will look unequally bright: that is correct.");
    }
    if (pattern == P_DIAG) {
        Serial.println("DIAG: p0=RED p1=GREEN p2=BLUE p3=WHITE p4=GRAY (raw).");
        Serial.println("If p0 is not red, press 'o' until it is.");
    }
#endif
}

static void selectAudioPattern(int p) {
    audioPattern = p;
    printState();
}

#ifdef BPML_BENCH
static uint8_t* calPtr() {
    switch (calChannel) {
        case 0: return &calR;
        case 1: return &calG;
        case 2: return &calB;
        default: return nullptr;
    }
}

static uint8_t* cutPtr() {
    switch (calChannel) {
        case 3: return &blackR;
        case 4: return &blackG;
        case 5: return &blackB;
        default: return nullptr;
    }
}

static void adjustCal(int delta) {
    if (calChannel <= 2) {  // gains, coarse steps
        uint8_t* v = calPtr();
        if (!v) return;
        *v = (delta > 0) ? ((*v > 255 - 16) ? 255 : (uint8_t)(*v + 16))
                         : ((*v >= 16) ? (uint8_t)(*v - 16) : 0);
        setCalibration(calR, calG, calB);
    } else {                // black cuts: unit steps, the interesting
                            // region is single-digit values
        uint8_t* v = cutPtr();
        if (!v) return;
        *v = (delta > 0) ? ((uint8_t)(*v > 254 ? 255 : *v + 1))
                         : ((uint8_t)(*v >= 1 ? *v - 1 : 0));
        setBlackLevel(blackR, blackG, blackB);
    }
    printCal();
}
#endif

static void cyclePattern() {
    // Shared by the serial 'p' key and the BOOT button: cycle the
    // pattern set of the active mode (audio when connected, classic
    // otherwise).
    if (a2dp.is_connected())
        selectAudioPattern((audioPattern + 1) % AP_COUNT);
    else
        selectPattern((pattern + 1) % P_COUNT);
}

static void handleSerial() {
    while (Serial.available()) {
        switch (Serial.read()) {
            case 'p': case ' ':
                cyclePattern();
                break;
            case '+':
#ifdef BPML_BENCH
                if (calChannel >= 0) { adjustCal(+1); break; }
#endif
                brightness = (brightness > 255 - 16) ? 255 : brightness + 16;
                printState();
                break;
            case '-':
#ifdef BPML_BENCH
                if (calChannel >= 0) { adjustCal(-1); break; }
#endif
                brightness = (brightness >= 16) ? brightness - 16 : 0;
                printState();
                break;
            case 'g': gammaOn = !gammaOn; printState(); break;
#ifdef BPML_BENCH
            case 'o': orderIdx = (orderIdx + 1) % 6; rebuildStrip(); printState(); break;
            case 'k': khz400 = !khz400; rebuildStrip(); printState(); break;
#endif
            case 'b': printBTStatus(); break;
            case 'x': setXmasPalette(!xmasPalette()); printState(); break;
#ifdef BPML_BENCH
            case 'c':
                if (pattern == P_FLOOR)
                    calChannel = (calChannel < 3) ? 3 : (calChannel < 5 ? calChannel + 1 : -1);
                else
                    calChannel = (calChannel + 2) % 7 - 1;  // none,R,G,B,Rcut,Gcut,Bcut
                printCal();
                break;
#endif
            case 'y':
                if (pairingPending) {
                    pairingPending = false;
                    a2dp.confirm_pin_code();
                    Serial.println("pairing: confirm sent");
                } else {
                    Serial.println("pairing: no request pending");
                }
                break;
            case '?': case 'h': printHelp(); break;
            default: break;  // ignore newlines and unknown keys
        }
    }
}

static int patternFromName(const char* name, const char* const* names, int count, int fallback) {
    for (int i = 0; i < count; i++) {
        if (strcmp(name, names[i]) == 0) return i;
    }
    Serial.printf("unknown pattern name '%s', using %s\n", name, names[fallback]);
    return fallback;
}

void setup() {
    Serial.begin(115200);
    delay(300);
    randomSeed(analogRead(0));  // seed only, noise quality irrelevant here
    pinMode(BUTTON_PIN, INPUT);  // the on-board BOOT button pull-up
    rebuildStrip();
    Serial.println();
#ifdef BPML_BENCH
    Serial.println("BPMusicLights stage 2: bluetooth (bench build)");
#else
    Serial.println("BPMusicLights stage 2: bluetooth");
#endif
    Serial.printf("pair with: %s\n", BT_NAME);
    printHelp();
    pattern = patternFromName(DEFAULT_PATTERN, PATTERN_NAMES, P_COUNT, P_STATIC);
    audioPattern = patternFromName(DEFAULT_AUDIO_PATTERN, AUDIO_PATTERN_NAMES, AP_COUNT, AP_GLOW);
    selectPattern(pattern);
    selectAudioPattern(audioPattern);
    if (PAIRING_REQUIRE_CONFIRM) {
        a2dp.activate_pin_code(true);  // numeric comparison instead of just-works
        a2dp.set_on_pin_code_request(onPinCodeRequest);
    }
    bandsInit(bandF, 44100.0f);
    a2dp.set_stream_reader(audioReader, false);  // no I2S output, we consume PCM
    a2dp.start(BT_NAME);
    delay(2000);  // let the stack come up before asking it for status
    printBTStatus();
}

void loop() {
    handleSerial();
    static uint32_t lastFrame = 0;
    static bool btLast = false;
    const uint32_t now = millis();
    const bool bt = a2dp.is_connected();
    if (bt != btLast) {
        btLast = bt;
        Serial.printf("bt %s\n", bt ? "connected" : "disconnected");
    }
    if (now - lastFrame >= FRAME_MS) {
        lastFrame = now;
        // BOOT button: another 'p'. The 20 ms frame rate debounces; the
        // action fires on the press edge only.
        const bool pressed = digitalRead(BUTTON_PIN) == LOW;
        static bool buttonPrev = false;
        if (pressed && !buttonPrev) cyclePattern();
        buttonPrev = pressed;
        if (bt) {
            if (now - lastAudioMs < AUDIO_TIMEOUT_MS) {
                switch (audioPattern) {
                    case AP_GLOW:   renderGlow();      break;
                    case AP_BRIGHT: renderBright();    break;
                    case AP_COLOR:  renderColorOnly(); break;
                    case AP_WAVES:  renderWaves(now);  break;
                    case AP_STRIPES: renderStripes(now); break;
                    case AP_BANDS:  renderBands();     break;
                }
            } else {
                renderStandby();
            }
        } else {
            switch (pattern) {
#ifdef BPML_BENCH
                case P_DIAG:    renderDiag();      break;
                case P_RAMP:    renderRamp();      break;
                case P_FLOOR:   renderFloor();     break;
                case P_CAL:     renderCal();       break;
#endif
                case P_STATIC:  renderStatic();    break;
                case P_TWINKLE: renderTwinkle();   break;
                case P_CHASE:   renderChase(now);  break;
                case P_CYCLE:   renderCycle(now);  break;
            }
        }
        strip->show();
    }
}

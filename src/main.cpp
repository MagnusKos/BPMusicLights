#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include "config.h"
#include "colors.h"

// Stage 1: bench bring-up, no Bluetooth, no audio. Plain christmas lights
// plus the tuning tools (raw channel test, grayscale ramp, live toggles).

enum Pattern { P_DIAG, P_RAMP, P_STATIC, P_TWINKLE, P_CHASE, P_CYCLE, P_COUNT };
const char* const PATTERN_NAMES[P_COUNT] = {"diag", "ramp", "static", "twinkle", "chase", "cycle"};

static Adafruit_NeoPixel* strip = nullptr;
static int pattern = P_STATIC;
static uint8_t brightness = DEFAULT_BRIGHTNESS;
static bool gammaOn = true;
static int orderIdx = 0;  // RGB to start; run DIAG and press 'o' until p0 is red
static bool khz400 = LED_KHZ400_DEFAULT;

static const uint8_t ORDERS[] = {NEO_RGB, NEO_GRB, NEO_RBG, NEO_BRG, NEO_GBR, NEO_BGR};
static const char* const ORDER_NAMES[] = {"RGB", "GRB", "RBG", "BRG", "GBR", "BGR"};

static Hsv px[LED_COUNT];  // per-pixel state for twinkle

static void rebuildStrip() {
    delete strip;
    strip = new Adafruit_NeoPixel(LED_COUNT, LED_PIN,
                                   ORDERS[orderIdx] + (khz400 ? NEO_KHZ400 : 0));
    strip->begin();
    strip->show();
}

static void printState() {
    Serial.printf("pattern=%s order=%s speed=%skHz gamma=%s brightness=%d/255\n",
                  PATTERN_NAMES[pattern], ORDER_NAMES[orderIdx],
                  khz400 ? "400" : "800", gammaOn ? "on" : "off", brightness);
}

static void printHelp() {
    Serial.println("keys: p next pattern | +/- brightness | g gamma | o color order | k 400/800kHz | ? help");
}

static void setPixel(int i, Hsv c) {
    Rgb rgb = hsvToRgb(sanitize(c));
    if (gammaOn) rgb = gammaCorrect(rgb);
    rgb = dim(rgb, brightness);  // after gamma: linear master fader
    strip->setPixelColor(i, rgb.r, rgb.g, rgb.b);
}

static void setPixelRaw(int i, uint8_t r, uint8_t g, uint8_t b) {
    strip->setPixelColor(i, r, g, b);
}

static void clearAll() {
    for (int i = 0; i < LED_COUNT; i++) setPixelRaw(i, 0, 0, 0);
}

// --- patterns ---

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

static void renderStatic() {
    for (int i = 0; i < LED_COUNT; i++) setPixel(i, PALETTE[0]);
}

static void renderTwinkle() {
    for (int i = 0; i < LED_COUNT; i++) {
        if (px[i].v > 4) px[i].v = (uint8_t)(px[i].v * 250 >> 8);
        else px[i].v = 0;
        setPixel(i, px[i]);
    }
    // a few relights per second on average
    if (random(100) < 30) {
        Hsv c = PALETTE[random(PALETTE_SIZE)];
        c.v = (uint8_t)(140 + random(116));
        px[random(LED_COUNT)] = c;
    }
}

static void renderChase(uint32_t now) {
    clearAll();
    const int TAIL = 12;
    const int head = (int)(now / 70) % (LED_COUNT + TAIL);
    Hsv c = PALETTE[(now / 3000) % PALETTE_SIZE];
    for (int t = 0; t < TAIL; t++) {
        const int idx = head - t;
        if (idx < 0 || idx >= LED_COUNT) continue;
        Hsv cc = c;
        cc.v = (uint8_t)(255 - t * 255 / TAIL);
        setPixel(idx, cc);
    }
}

static void renderCycle(uint32_t now) {
    for (int i = 0; i < LED_COUNT; i++) {
        Hsv c;
        c.h = (uint16_t)((now / 25 + i * 7) % 360);
        c.s = 170;
        c.v = 170;
        setPixel(i, c);
    }
}

// --- control ---

static void selectPattern(int p) {
    pattern = p;
    if (pattern == P_TWINKLE) {
        for (auto& c : px) c = {0, 0, 0};
    }
    printState();
    if (pattern == P_RAMP) {
        Serial.println("RAMP: raw grayscale, ignores brightness; 'g' toggles gamma.");
    }
    if (pattern == P_DIAG) {
        Serial.println("DIAG: p0=RED p1=GREEN p2=BLUE p3=WHITE p4=GRAY (raw).");
        Serial.println("If p0 is not red, press 'o' until it is.");
    }
}

static void handleSerial() {
    while (Serial.available()) {
        switch (Serial.read()) {
            case 'p': case ' ': selectPattern((pattern + 1) % P_COUNT); break;
            case '+':
                brightness = (brightness > 255 - 16) ? 255 : brightness + 16;
                printState();
                break;
            case '-':
                brightness = (brightness >= 16) ? brightness - 16 : 0;
                printState();
                break;
            case 'g': gammaOn = !gammaOn; printState(); break;
            case 'o': orderIdx = (orderIdx + 1) % 6; rebuildStrip(); printState(); break;
            case 'k': khz400 = !khz400; rebuildStrip(); printState(); break;
            case '?': case 'h': printHelp(); break;
            default: break;  // ignore newlines and unknown keys
        }
    }
}

void setup() {
    Serial.begin(115200);
    delay(300);
    randomSeed(analogRead(0));  // seed only, noise quality irrelevant here
    rebuildStrip();
    Serial.println();
    Serial.println("BPMusicLights stage 1: christmas lights");
    printHelp();
    selectPattern(P_STATIC);
}

void loop() {
    handleSerial();
    static uint32_t lastFrame = 0;
    const uint32_t now = millis();
    if (now - lastFrame >= FRAME_MS) {
        lastFrame = now;
        switch (pattern) {
            case P_DIAG:    renderDiag();      break;
            case P_RAMP:    renderRamp();      break;
            case P_STATIC:  renderStatic();    break;
            case P_TWINKLE: renderTwinkle();   break;
            case P_CHASE:   renderChase(now);  break;
            case P_CYCLE:   renderCycle(now);  break;
        }
        strip->show();
    }
}

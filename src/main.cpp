#include <Arduino.h>
#include <Adafruit_NeoPixel.h>

// ---- Wiring and timing ------------------------------------------------------
constexpr uint8_t LED_PIN = 16;
constexpr uint16_t LED_COUNT = 89;
constexpr uint8_t BRIGHTNESS = 64;
constexpr uint32_t PATTERN_DURATION_MS = 10000;
constexpr uint32_t FRAME_INTERVAL_MS = 30;

// ---- Star geometry ----------------------------------------------------------
// The strip is one continuous chain around the star outline, starting at the
// bottom tip. Each segment runs between a star tip and an inner notch.
// `startsAtTip` says which end of the segment the chain begins at.
// Counts were estimated from the photo: 9 LEDs per edge (8 on one edge), so
// each arm holds 17-18 LEDs. Adjust `count` / `startsAtTip` if your strip differs.
struct Segment {
  uint8_t arm;  // 0 bottom, 1 left, 2 top-left, 3 top-right, 4 right
  bool startsAtTip;
  uint8_t count;
};

constexpr Segment SEGMENTS[] = {
    {0, true, 9},   // bottom tip -> lower-left notch   (red)
    {1, false, 9},  // lower-left notch -> left tip     (magenta)
    {1, true, 9},   // left tip -> left notch           (magenta)
    {2, false, 9},  // left notch -> top-left tip       (purple)
    {2, true, 9},   // top-left tip -> top notch        (blue)
    {3, false, 9},  // top notch -> top-right tip       (cyan)
    {3, true, 8},   // top-right tip -> right notch     (teal)
    {4, false, 9},  // right notch -> right tip         (green)
    {4, true, 9},   // right tip -> lower-right notch   (yellow)
    {0, false, 9},  // lower-right notch -> bottom tip  (yellow)
};

constexpr uint16_t segmentTotal() {
  uint16_t total = 0;
  for (const Segment &s : SEGMENTS) total += s.count;
  return total;
}
static_assert(segmentTotal() == LED_COUNT, "SEGMENTS must add up to LED_COUNT");

// Arm colour hues: bottom red, left magenta, top-left blue, top-right cyan, right green.
constexpr uint16_t ARM_HUE[5] = {0, 54000, 43690, 32768, 21845};
// Arms in clockwise order starting at the top-left tip.
constexpr uint8_t CLOCKWISE[5] = {2, 3, 4, 0, 1};

Adafruit_NeoPixel pixel(LED_COUNT, LED_PIN, NEO_GBR + NEO_KHZ800);
uint32_t lastFrame = 0;

uint8_t ledArm[LED_COUNT];  // which arm each LED sits on
uint8_t ledRad[LED_COUNT];  // 0 = inner notch (centre), 255 = star tip

void buildLedMap() {
  uint16_t i = 0;
  for (const Segment &s : SEGMENTS) {
    for (uint8_t k = 0; k < s.count; k++, i++) {
      const float t = (k + 0.5f) / s.count;  // 0..1 along the chain
      const float rad = s.startsAtTip ? 1.0f - t : t;
      ledArm[i] = s.arm;
      ledRad[i] = (uint8_t)(rad * 255.0f);
    }
  }
}

// ---- Helpers ----------------------------------------------------------------
uint8_t clampU8(int v) { return v < 0 ? 0 : (v > 255 ? 255 : (uint8_t)v); }

uint32_t hashU32(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352dU;
  x ^= x >> 15;
  x *= 0x846ca68bU;
  x ^= x >> 16;
  return x;
}

uint32_t scaledColor(uint32_t color, uint8_t amount) {
  const uint8_t red = (color >> 16) & 0xFF;
  const uint8_t green = (color >> 8) & 0xFF;
  const uint8_t blue = color & 0xFF;
  return pixel.Color((uint16_t)red * amount / 255,
                     (uint16_t)green * amount / 255,
                     (uint16_t)blue * amount / 255);
}

void fillAll(uint32_t color) {
  for (uint16_t i = 0; i < LED_COUNT; i++) pixel.setPixelColor(i, color);
}

// Draws a comet head with a tail that fades out over `len` LEDs.
// `forward` = tail trails toward lower LED indices.
void addComet(uint16_t head, uint8_t len, uint32_t color, bool forward) {
  for (uint8_t d = 0; d < len; d++) {
    const uint16_t i = forward ? (head + LED_COUNT - d) % LED_COUNT
                               : (head + d) % LED_COUNT;
    const uint8_t amount = (uint16_t)(len - d) * (len - d) * 255 / (len * len);
    pixel.setPixelColor(i, scaledColor(color, amount));
  }
}

// Expanding (outward) or collapsing (inward) ring of colour through the star.
void ringWave(uint32_t age, bool outward) {
  constexpr uint16_t PERIOD = 1200;
  const uint16_t t = age % PERIOD;
  const int ring = outward ? (t * 255) / PERIOD : 255 - (t * 255) / PERIOD;
  for (uint16_t i = 0; i < LED_COUNT; i++) {
    const int dist = abs((int)ledRad[i] - ring);
    const uint8_t amount = clampU8(255 - dist * 6);
    const uint16_t hue = ARM_HUE[ledArm[i]] + (uint16_t)(age / 25);
    pixel.setPixelColor(i, scaledColor(pixel.ColorHSV(hue, 255, 255), amount));
  }
}

// ---- Animations (12) --------------------------------------------------------

// 1. A white-gold comet racing around the whole outline.
void shootingStar(uint32_t age) {
  fillAll(pixel.Color(0, 0, 4));
  const uint16_t head = (age * LED_COUNT / 1400) % LED_COUNT;
  addComet(head, 24, pixel.Color(255, 230, 160), true);
}

// 2. Arms light one after another, clockwise from the top-left tip.
void armChase(uint32_t age) {
  const uint8_t step = (age / 450) % 5;
  const uint8_t current = CLOCKWISE[step];
  const uint8_t previous = CLOCKWISE[(step + 4) % 5];
  for (uint16_t i = 0; i < LED_COUNT; i++) {
    const uint8_t arm = ledArm[i];
    const uint8_t val = arm == current ? 255 : (arm == previous ? 50 : 4);
    pixel.setPixelColor(i, pixel.ColorHSV(ARM_HUE[arm], 255, val));
  }
}

// 3. Warm light that glows brightest at the five tips and breathes slowly.
void tipGlow(uint32_t age) {
  const float phase = (age % 1600) * 6.28318f / 1600.0f;
  const float breath = 0.5f + 0.5f * sinf(phase);
  for (uint16_t i = 0; i < LED_COUNT; i++) {
    const float r = ledRad[i] / 255.0f;
    const float level = (0.15f + 0.85f * r * r * r) * (0.3f + 0.7f * breath);
    pixel.setPixelColor(i, scaledColor(pixel.Color(255, 140, 30), clampU8((int)(level * 255))));
  }
}

// 4. Rings of arm colour burst out from the centre notches to the tips.
void centerBurst(uint32_t age) { ringWave(age, true); }

// 5. Rings of colour fall inward from the tips toward the centre.
void inwardCollapse(uint32_t age) { ringWave(age, false); }

// 6. Lightning: a jagged flash runs along the outline, flickers, and fades.
void lightning(uint32_t age) {
  constexpr uint16_t PERIOD = 1800;
  constexpr uint16_t FLASH_MS = 400;
  fillAll(pixel.Color(0, 0, 4));
  const uint32_t strike = age / PERIOD;
  const uint16_t t = age % PERIOD;
  if (t >= FLASH_MS) return;
  if (((t / 50) % 2 == 1) && t > 60) return;  // flicker off every other 50 ms
  const uint32_t h = hashU32(strike + 1);
  const uint16_t start = h % LED_COUNT;
  const uint8_t len = 20 + (h >> 8) % 25;
  const uint8_t fade = clampU8(255 - (int)t * 255 / FLASH_MS);
  for (uint8_t d = 0; d < len; d++) {
    const uint16_t i = (start + d) % LED_COUNT;
    // Skip some LEDs so the bolt looks broken up rather than solid.
    if (hashU32(strike * 131u + i) % 5 == 0) continue;
    pixel.setPixelColor(i, scaledColor(pixel.Color(200, 220, 255), fade));
  }
}

// 7. Red and green racers chase each other around the star in opposite directions.
void candyCaneRace(uint32_t age) {
  fillAll(0);
  const uint16_t head = (age * LED_COUNT / 1100) % LED_COUNT;
  const uint16_t backHead = (LED_COUNT - head) % LED_COUNT;
  addComet(head, 18, pixel.Color(255, 0, 20), true);
  addComet(backHead, 18, pixel.Color(0, 255, 40), false);
}

// 8. Each arm carries its own slice of the rainbow, flowing outward and cycling.
void armRainbow(uint32_t age) {
  for (uint16_t i = 0; i < LED_COUNT; i++) {
    const uint16_t hue = (uint16_t)(ledArm[i] * 13107u + ledRad[i] * 90u + age / 10u);
    pixel.setPixelColor(i, pixel.gamma32(pixel.ColorHSV(hue, 255, 200)));
  }
}

// 9. Ember waves rise from the centre to the tips with per-LED flicker.
void emberRise(uint32_t age) {
  const float t = age / 1000.0f;
  for (uint16_t i = 0; i < LED_COUNT; i++) {
    const float wave = sinf(ledRad[i] * 0.06f - t * 5.0f + ledArm[i] * 1.3f);
    const float flicker = 0.75f + 0.25f * sinf(t * 37.0f + i * 2.1f);
    const float level = (0.2f + 0.8f * (wave * 0.5f + 0.5f)) * flicker;
    pixel.setPixelColor(i, scaledColor(pixel.Color(255, 60, 0), clampU8((int)(level * 255))));
  }
}

// 10. Symmetric pairs take turns: top pair, side pair, then the bottom arm.
void mirrorPairs(uint32_t age) {
  const uint8_t group = (age / 800) % 3;
  for (uint16_t i = 0; i < LED_COUNT; i++) {
    const uint8_t arm = ledArm[i];
    const uint8_t armGroup = (arm == 2 || arm == 3) ? 0 : ((arm == 1 || arm == 4) ? 1 : 2);
    const bool on = armGroup == group;
    const uint8_t val = on ? clampU8(120 + ledRad[i] / 2) : 6;
    pixel.setPixelColor(i, pixel.ColorHSV(ARM_HUE[arm], 255, val));
  }
}

// 11. Red double-beat that swells harder at the tips.
void heartbeat(uint32_t age) {
  const uint16_t t = age % 1000;
  float env = 0.0f;
  if (t < 140) {
    env = 1.0f - t / 140.0f;
  } else if (t >= 220 && t < 400) {
    env = 0.7f * (1.0f - (t - 220) / 180.0f);
  }
  for (uint16_t i = 0; i < LED_COUNT; i++) {
    const float tip = 0.4f + 0.6f * (ledRad[i] / 255.0f);
    const uint8_t amount = clampU8(6 + (int)(env * tip * 249.0f));
    pixel.setPixelColor(i, scaledColor(pixel.Color(255, 10, 30), amount));
  }
}

// 12. Candle-like amber flicker, each LED changing every 120 ms.
void candleGlow(uint32_t age) {
  const uint32_t step = age / 120;
  for (uint16_t i = 0; i < LED_COUNT; i++) {
    const uint8_t level = 70 + hashU32(i * 977u + step * 131u) % 130;
    pixel.setPixelColor(i, scaledColor(pixel.Color(255, 110, 15), level));
  }
}

// ---- Pattern table ----------------------------------------------------------
using PatternFn = void (*)(uint32_t);
constexpr PatternFn PATTERNS[] = {
    shootingStar, armChase,   tipGlow,       centerBurst,
    inwardCollapse, lightning, candyCaneRace, armRainbow,
    emberRise,    mirrorPairs, heartbeat,    candleGlow,
};
constexpr uint8_t PATTERN_COUNT = sizeof(PATTERNS) / sizeof(PATTERNS[0]);

void setup() {
  pixel.begin();
  pixel.setBrightness(BRIGHTNESS);
  pixel.clear();
  pixel.show();
  buildLedMap();
}

void loop() {
  const uint32_t now = millis();
  if (now - lastFrame < FRAME_INTERVAL_MS) return;
  lastFrame = now;

  const uint8_t pattern = (now / PATTERN_DURATION_MS) % PATTERN_COUNT;
  const uint32_t age = now % PATTERN_DURATION_MS;
  PATTERNS[pattern](age);
  pixel.show();
}

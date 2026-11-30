#include "led_controller.h"
#include <Adafruit_NeoPixel.h>

static Adafruit_NeoPixel strip(NUM_LEDS, PIN_LED_DATA, NEO_GRB + NEO_KHZ800);
static constexpr unsigned long LED_FRAME_MS = 16; // ~60 FPS

static constexpr uint8_t  PREVIEW_DIM             = 70;
static constexpr int      BEAT_FLOOR              = 60;
static constexpr uint16_t RELEASE_BLINK_HALF_MS   = 60;
static constexpr uint16_t OVERTIME_BLINK_HALF_MS  = 120;
static constexpr uint16_t EARLY_BLINK_HALF_MS     = 70;
static constexpr float    RIPPLE_MAX_RADIUS       = 10.0f;

void LedController::begin(SystemState* state) {
  _state = state;
  strip.begin();
  strip.setBrightness(_state->ledBrightness);
  strip.clear();
  strip.show();
}

int LedController::noteToLedIndex(uint8_t note) {
  if (_state->numKeys == 0) return -1;
  int rel = (int)note - (int)_state->midiStart;
  if (rel < 0 || rel >= (int)_state->numKeys) return -1;

  int mapped = (rel * (int)ACTIVE_LEDS) / (int)_state->numKeys;
  int idx = ((int)NUM_LEDS - 1) - mapped;
  if (idx < 0 || idx >= (int)NUM_LEDS) return -1;
  return idx;
}

void LedController::setA(int idx, uint32_t color) {
  if (idx >= 0 && idx < (int)NUM_LEDS) {
    strip.setPixelColor(idx, color);
  }
}

void LedController::setB(int idx, uint32_t color) {
  int b = idx - 1;
  if (b >= 0 && b < (int)NUM_LEDS) {
    strip.setPixelColor(b, color);
  }
}

uint32_t LedController::scaleColor(uint32_t color, uint8_t scale) {
  uint8_t r = (uint8_t)((((color >> 16) & 0xFF) * scale) >> 8);
  uint8_t g = (uint8_t)((((color >> 8)  & 0xFF) * scale) >> 8);
  uint8_t b = (uint8_t)((( color        & 0xFF) * scale) >> 8);
  return strip.Color(r, g, b);
}

uint8_t LedController::beatBrightness(uint8_t phasePct) {
  int level = map(constrain((int)phasePct, 0, 100), 0, 100, 255, BEAT_FLOOR);
  return (uint8_t)(((uint16_t)level * level) / 255);
}

bool LedController::blinkOn(uint16_t halfPeriodMs) {
  return ((millis() / halfPeriodMs) % 2) == 0;
}

uint32_t LedController::getDurationColor(uint8_t cls) {
  switch (cls) {
    case 0:  return strip.Color(150, 0, 255);
    case 1:  return strip.Color(255, 0, 130);
    case 2:  return strip.Color(255, 190, 0);
    default: return strip.Color(200, 200, 200);
  }
}

void LedController::update() {
  unsigned long now = millis();
  if (now - _lastFrameMs < LED_FRAME_MS) return;
  _lastFrameMs = now;

  strip.setBrightness(_state->ledBrightness);
  strip.clear();

  auto getRgbColor = [&](int ledIdx, uint32_t tMs) -> uint32_t {
    uint16_t hue = (uint16_t)(((tMs / 15) + (uint16_t)(max(0, ledIdx) * 3)) & 0xFFFF);
    return strip.gamma32(strip.ColorHSV(hue, 255, 255));
  };

  // 0. Backlight (stale podswietlenie klawiszy z wlasna jasnoscia i kolorem)
  if (_state->backlightEnabled) {
    uint32_t blRaw = _state->rgbEnabled
        ? getRgbColor(0, now)
        : strip.Color(_state->backlightR, _state->backlightG, _state->backlightB);
    uint32_t blCol = scaleColor(blRaw, _state->backlightBri);
    for (int i = 0; i < (int)NUM_LEDS; i++) {
      strip.setPixelColor(i, blCol);
    }
  }

  const RenderFrameData& f = _state->frame;

  // TRYB LIVE: SOLID, FADE (z zadawanym czasem wygaszania) oraz RIPPLE
  if (_state->gameMode == MODE_LIVE) {
    if (_state->liveEffect == LIVE_RIPPLE) {
      for (uint8_t s = 0; s < 8; s++) {
        const LiveRippleVisual& rip = f.liveRipples[s];
        if (!rip.active) continue;
        int centerIdx = noteToLedIndex(rip.note);
        if (centerIdx < 0) continue;

        float p = (float)(now - rip.startMs) / (float)max((uint32_t)1, rip.durationMs);
        if (p >= 1.0f) continue;

        float radius  = p * RIPPLE_MAX_RADIUS;
        float fadeOut = 1.0f - p;
        int span = (int)ceilf(radius) + 1;

        for (int d = -span; d <= span; d++) {
          int targetIdx = centerIdx + d;
          if (targetIdx < 0 || targetIdx >= (int)NUM_LEDS) continue;
          float ring = 1.0f - fabsf(fabsf((float)d) - radius);
          if (ring > 0.0f) {
            uint8_t lvl = (uint8_t)constrain(ring * fadeOut * 255.0f, 0.0f, 255.0f);
            uint32_t col = _state->rgbEnabled
                ? getRgbColor(targetIdx, now)
                : strip.Color(_state->liveR, _state->liveG, _state->liveB);
            strip.setPixelColor(targetIdx, scaleColor(col, lvl));
          }
        }
      }
    }

    for (int note = 0; note < 128; note++) {
      int idx = noteToLedIndex(note);
      if (idx < 0) continue;

      uint32_t liveCol = _state->rgbEnabled
          ? getRgbColor(idx, now)
          : strip.Color(_state->liveR, _state->liveG, _state->liveB);

      if (f.activeKeys[note]) {
        setA(idx, liveCol);
        setB(idx, liveCol);
      } else if (_state->liveEffect == LIVE_FADE && f.liveFade[note].active) {
        uint32_t elapsedFade = now - f.liveFade[note].releaseMs;
        uint32_t totalFade   = max((uint16_t)50, _state->liveFadeMs);
        if (elapsedFade < totalFade) {
          uint8_t remScale = (uint8_t)(((totalFade - elapsedFade) * 255UL) / totalFade);
          uint32_t fadedCol = scaleColor(liveCol, remScale);
          setA(idx, fadedCol);
          setB(idx, fadedCol);
        }
      }
    }

    strip.show();
    return;
  }

  const uint32_t DEFAULT_HOLD_COLOR = strip.Color(0, 200, 255);
  const uint32_t STOP_COLOR         = strip.Color(255, 0, 0);

  // 1. Nadchodzace nuty (Preview)
  for (int note = 0; note < 128; note++) {
    if (f.upcomingKeys[note]) {
      int idx = noteToLedIndex(note);
      if (idx >= 0) {
        setA(idx, strip.Color(80, 40, 0));
        setB(idx, scaleColor(getDurationColor(f.upcomingCls[note]), PREVIEW_DIM));
      }
    }
  }

  // 2. Wcisniete klawisze przez gracza
  for (int note = 0; note < 128; note++) {
    if (f.activeKeys[note]) {
      int idx = noteToLedIndex(note);
      if (idx >= 0) {
        uint32_t hCol = _state->rgbEnabled ? getRgbColor(idx, now) : DEFAULT_HOLD_COLOR;
        setA(idx, hCol);
        setB(idx, hCol);
      }
    }
  }

  // 3. Trzymane nuty
  for (uint8_t i = 0; i < f.heldCount; i++) {
    const HeldNoteVisual& h = f.heldNotes[i];
    int idx = noteToLedIndex(h.note);
    if (idx < 0) continue;

    uint32_t hCol = _state->rgbEnabled ? getRgbColor(idx, now) : DEFAULT_HOLD_COLOR;
    if (h.state == HOLD_STATE_HOLD) {
      setA(idx, hCol);
      setB(idx, scaleColor(hCol, beatBrightness(h.phasePct)));
    } else if (h.state == HOLD_STATE_RELEASE_NOW) {
      if (blinkOn(RELEASE_BLINK_HALF_MS)) {
        setA(idx, STOP_COLOR);
        setB(idx, STOP_COLOR);
      }
    } else if (h.state == HOLD_STATE_OVER_BLINK) {
      if (blinkOn(OVERTIME_BLINK_HALF_MS)) {
        setA(idx, STOP_COLOR);
        setB(idx, STOP_COLOR);
      }
    }
  }

  // 4. Aktualna nuta do wcisniecia - Hint
  if (f.hintNote >= 0 && f.hintNote < 128) {
    int idx = noteToLedIndex(f.hintNote);
    if (idx >= 0) {
      float angle = (now % 600) * (2.0f * PI / 600.0f);
      uint8_t pulse = (uint8_t)(137.0f + 117.0f * sinf(angle));
      uint32_t hintPrimary = _state->rgbEnabled ? getRgbColor(idx, now) : strip.Color(0, pulse, 0);
      setA(idx, hintPrimary);
      setB(idx, getDurationColor(f.hintCls));
    }
  }

  // 5. Puszczone za wczesnie
  if (blinkOn(EARLY_BLINK_HALF_MS)) {
    for (int note = 0; note < 128; note++) {
      if (f.earlyKeys[note]) {
        int idx = noteToLedIndex(note);
        if (idx >= 0) {
          setA(idx, STOP_COLOR);
          setB(idx, STOP_COLOR);
        }
      }
    }
  }

  // 6. Bledy uzytkownika
  for (int note = 0; note < 128; note++) {
    if (f.wrongKeys[note]) {
      int idx = noteToLedIndex(note);
      if (idx >= 0) {
        setA(idx, STOP_COLOR);
        setB(idx, STOP_COLOR);
      }
    }
  }

  strip.show();
}
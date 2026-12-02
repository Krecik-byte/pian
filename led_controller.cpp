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

static uint8_t applyVelocityScale(const SystemState* st, uint8_t baseVal, uint8_t vel) {
  if (!st || !st->accentCueEnabled) return baseVal;
  if (vel >= 100) return (uint8_t)constrain((int)baseVal + ((255 - (int)baseVal) * 35) / 100, 10, 255);
  if (vel < 65)   return (uint8_t)constrain(((int)baseVal * 65) / 100, 6, 255);
  return baseVal;
}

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
  if (!_state) return strip.Color(200, 200, 200);
  uint8_t c = (uint8_t)constrain((int)cls, 0, 3);
  return strip.Color(_state->durR[c], _state->durG[c], _state->durB[c]);
}

void LedController::update() {
  unsigned long now = millis();
  if (now - _lastFrameMs < LED_FRAME_MS) return;
  _lastFrameMs = now;

  strip.setBrightness(_state->ledBrightness);
  strip.clear();

  auto getKeyRainbowColor = [&](uint8_t note, uint8_t subPixelOffset, uint32_t tMs) -> uint32_t {
    uint8_t spd = constrain(_state->rgbSpeed, (uint8_t)1, (uint8_t)20);
    uint32_t rate = (uint32_t)spd * (uint32_t)spd;
    uint16_t baseHue = (uint16_t)(((tMs * rate) / 12) + ((uint16_t)note * 2400) + ((uint16_t)subPixelOffset * 2500)) & 0xFFFF;
    return strip.gamma32(strip.ColorHSV(baseHue, 255, 255));
  };

  auto getFingerColor = [&](uint8_t finger) -> uint32_t {
    uint8_t fIdx = (uint8_t)constrain((int)finger - 1, 0, 4);
    return strip.Color(_state->fingerR[fIdx], _state->fingerG[fIdx], _state->fingerB[fIdx]);
  };

  // 0. Backlight: zawsze niezalezny od RGB (staly kolor + wlasna jasnosc)
  if (_state->backlightEnabled) {
    uint32_t blRaw = strip.Color(_state->backlightR, _state->backlightG, _state->backlightB);
    uint32_t blCol = scaleColor(blRaw, _state->backlightBri);
    for (int i = 0; i < (int)NUM_LEDS; i++) {
      strip.setPixelColor(i, blCol);
    }
  }

  const RenderFrameData& f = _state->frame;

  // TRYB LIVE: SOLID, FADE oraz RIPPLE
  if (_state->gameMode == MODE_LIVE) {
    if (_state->liveEffect == LIVE_RIPPLE) {
      uint32_t solidRipCol = strip.Color(_state->liveR, _state->liveG, _state->liveB);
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
            uint32_t ripCol = _state->rgbEnabled
                ? getKeyRainbowColor(rip.note, (uint8_t)min(255, abs(d) * 2), now)
                : solidRipCol;
            strip.setPixelColor(targetIdx, scaleColor(ripCol, lvl));
          }
        }
      }
    }

    for (int note = 0; note < 128; note++) {
      int idx = noteToLedIndex(note);
      if (idx < 0) continue;

      if (f.activeKeys[note]) {
        uint32_t colA = _state->rgbEnabled
            ? getKeyRainbowColor((uint8_t)note, 0, now)
            : strip.Color(_state->liveR, _state->liveG, _state->liveB);
        uint32_t colB = _state->rgbEnabled
            ? getKeyRainbowColor((uint8_t)note, 1, now)
            : strip.Color(_state->liveR, _state->liveG, _state->liveB);
        setA(idx, colA);
        setB(idx, colB);
      } else if (_state->liveEffect == LIVE_FADE && f.liveFade[note].active) {
        uint32_t elapsedFade = now - f.liveFade[note].releaseMs;
        uint32_t totalFade   = max((uint16_t)50, _state->liveFadeMs);
        if (elapsedFade < totalFade) {
          uint8_t remScale = (uint8_t)(((totalFade - elapsedFade) * 255UL) / totalFade);
          uint32_t baseCol = _state->rgbEnabled
              ? getKeyRainbowColor((uint8_t)note, 0, f.liveFade[note].releaseMs)
              : strip.Color(_state->liveR, _state->liveG, _state->liveB);
          uint32_t fadedCol = scaleColor(baseCol, remScale);
          setA(idx, fadedCol);
          setB(idx, fadedCol);
        }
      }
    }

    strip.show();
    return;
  }

  // Uproszczony profil: aktualna nuta zielona (pulsuje), nastepna przygaszona zolta (bez dlugosci i hold)
  if (_state->cuePreset == CUE_SIMPLE) {
    if (f.nextNote >= 0 && f.nextNote < 128) {
      int nextIdx = noteToLedIndex((uint8_t)f.nextNote);
      if (nextIdx >= 0) {
        uint32_t dimYellow = scaleColor(strip.Color(255, 210, 0), 45);
        setA(nextIdx, dimYellow);
        setB(nextIdx, dimYellow);
      }
    }

    if (f.hintNote >= 0 && f.hintNote < 128) {
      int hintIdx = noteToLedIndex((uint8_t)f.hintNote);
      if (hintIdx >= 0) {
        float angle = (now % 600) * (2.0f * PI / 600.0f);
        uint8_t pulse = (uint8_t)(137.0f + 117.0f * sinf(angle));
        uint32_t greenCol = strip.Color(0, pulse, 0);
        setA(hintIdx, greenCol);
        setB(hintIdx, greenCol);
      }
    }

    for (int note = 0; note < 128; note++) {
      if (f.activeKeys[note]) {
        int idx = noteToLedIndex(note);
        if (idx >= 0) {
          uint32_t actCol = _state->rgbEnabled ? getKeyRainbowColor((uint8_t)note, 0, now) : strip.Color(0, 200, 255);
          setA(idx, actCol);
          setB(idx, actCol);
        }
      }
    }

    if (blinkOn(EARLY_BLINK_HALF_MS)) {
      for (int note = 0; note < 128; note++) {
        if (f.earlyKeys[note]) {
          int idx = noteToLedIndex(note);
          if (idx >= 0) {
            setA(idx, strip.Color(255, 0, 0));
            setB(idx, strip.Color(255, 0, 0));
          }
        }
      }
    }

    for (int note = 0; note < 128; note++) {
      if (f.wrongKeys[note]) {
        int idx = noteToLedIndex(note);
        if (idx >= 0) {
          setA(idx, strip.Color(255, 0, 0));
          setB(idx, strip.Color(255, 0, 0));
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
        uint8_t upScale = applyVelocityScale(_state, PREVIEW_DIM, f.upcomingVel[note]);
        uint32_t baseA = strip.Color(80, 40, 0);
        uint32_t baseB = getDurationColor(f.upcomingCls[note]);

        if (_state->fingerColorEnabled) {
          uint32_t finCol = getFingerColor(f.upcomingFin[note]);
          baseA = finCol;
          baseB = finCol;
        } else if (_state->durationColorEnabled) {
          baseA = baseB;
        }

        setA(idx, scaleColor(baseA, upScale));
        setB(idx, scaleColor(baseB, upScale));
      }
    }
  }

  // 2. Wcisniete klawisze przez gracza
  for (int note = 0; note < 128; note++) {
    if (f.activeKeys[note]) {
      int idx = noteToLedIndex(note);
      if (idx >= 0) {
        uint32_t colA = _state->rgbEnabled ? getKeyRainbowColor((uint8_t)note, 0, now) : DEFAULT_HOLD_COLOR;
        uint32_t colB = _state->rgbEnabled ? getKeyRainbowColor((uint8_t)note, 1, now) : DEFAULT_HOLD_COLOR;
        setA(idx, colA);
        setB(idx, colB);
      }
    }
  }

  // 3. Trzymane nuty
  if (_state->holdCueEnabled) {
    for (uint8_t i = 0; i < f.heldCount; i++) {
      const HeldNoteVisual& h = f.heldNotes[i];
      int idx = noteToLedIndex(h.note);
      if (idx < 0) continue;

      if (h.state == HOLD_STATE_HOLD) {
        uint32_t colA = _state->rgbEnabled ? getKeyRainbowColor(h.note, 0, now) : DEFAULT_HOLD_COLOR;
        uint32_t colB = _state->rgbEnabled ? getKeyRainbowColor(h.note, 1, now) : DEFAULT_HOLD_COLOR;
        setA(idx, colA);
        setB(idx, scaleColor(colB, beatBrightness(h.phasePct)));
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
  }

  // 4. Aktualna nuta do wcisniecia - Hint
  if (f.hintNote >= 0 && f.hintNote < 128) {
    int idx = noteToLedIndex(f.hintNote);
    if (idx >= 0) {
      float angle = (now % 600) * (2.0f * PI / 600.0f);
      uint8_t pulse = (uint8_t)(137.0f + 117.0f * sinf(angle));
      pulse = applyVelocityScale(_state, pulse, f.hintVel);

      uint32_t colA = strip.Color(0, pulse, 0);
      uint32_t colB = getDurationColor(f.hintCls);

      if (_state->fingerColorEnabled) {
        uint32_t finCol = getFingerColor(f.hintFinger);
        colA = scaleColor(finCol, pulse);
        colB = scaleColor(finCol, pulse);
      } else if (_state->durationColorEnabled) {
        colA = scaleColor(colB, pulse);
      }

      setA(idx, colA);
      setB(idx, colB);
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
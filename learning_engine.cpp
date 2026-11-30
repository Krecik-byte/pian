#include "learning_engine.h"

// Progi dlugosci nuty w sekundach (zgodnie z learning_tool.py)
static constexpr float DUR_THRESH_0 = 0.35f;
static constexpr float DUR_THRESH_1 = 0.80f;
static constexpr float DUR_THRESH_2 = 1.60f;

static constexpr float RELEASE_FLASH_S        = 0.40f;
static constexpr float OVERTIME_BLINK_AFTER_S = 2.00f;
static constexpr float EARLY_MIN_S            = 0.15f;
static constexpr float EARLY_FRACTION         = 0.20f;
static constexpr int32_t HOLD_POINTS          = 50;
static constexpr uint32_t RIPPLE_DURATION_MS  = 450;

void LearningEngine::begin(SystemState* state) {
  _state = state;
  loadBuiltinDemoSong();
  resetSong();
}

uint8_t LearningEngine::computeDurationClass(float duration) {
  if (duration < DUR_THRESH_0) return 0; // krotka
  if (duration < DUR_THRESH_1) return 1; // srednia
  if (duration < DUR_THRESH_2) return 2; // dluga
  return 3;                              // bardzo dluga
}

void LearningEngine::loadBuiltinDemoSong() {
  const uint8_t melody[] = {
    64, 64, 65, 67,  67, 65, 64, 62,  60, 60, 62, 64,  64, 62, 62
  };
  const float durations[] = {
    0.45f, 0.45f, 0.45f, 0.45f,
    0.45f, 0.45f, 0.45f, 0.45f,
    0.45f, 0.45f, 0.45f, 0.45f,
    0.70f, 0.25f, 1.10f
  };

  _noteCount = sizeof(melody) / sizeof(melody[0]);
  float t = 1.0f;
  for (uint16_t i = 0; i < _noteCount; i++) {
    _notes[i].note      = melody[i];
    _notes[i].startTime = t;
    _notes[i].duration  = durations[i];
    _notes[i].durClass  = computeDurationClass(durations[i]);
    _notes[i].hit       = false;
    t += durations[i] + 0.05f;
  }
}

bool LearningEngine::loadCustomSong(const SongNote* notes, uint16_t count, float beatDuration) {
  if (!notes || count == 0) return false;
  if (count > MAX_SONG_NOTES) count = MAX_SONG_NOTES;

  _beatDuration = (beatDuration > 0.05f) ? beatDuration : 0.5f;
  _noteCount = count;

  for (uint16_t i = 0; i < count; i++) {
    _notes[i] = notes[i];
    _notes[i].durClass = computeDurationClass(_notes[i].duration);
    _notes[i].hit = false;
  }

  resetSong();
  setFeedback("NOWY UTWOR!", 1200);
  return true;
}

void LearningEngine::resetSong() {
  _virtualTime = 0.0f;
  _state->score = 0;
  _state->isWaiting = false;
  _state->songFinished = false;
  for (uint16_t i = 0; i < _noteCount; i++) {
    _notes[i].hit = false;
  }
  for (int i = 0; i < 128; i++) {
    _heldNoteIdx[i] = -1;
    _wrongExpireMs[i] = 0;
    _earlyExpireMs[i] = 0;
    _state->frame.activeKeys[i] = false;
    _state->frame.liveFade[i].active = false;
  }
  for (uint8_t r = 0; r < 8; r++) {
    _state->frame.liveRipples[r].active = false;
  }
  setFeedback(_state->gameMode == MODE_LIVE ? "TRYB LIVE" : "START!", 800);
}

void LearningEngine::startCalibration() {
  _state->calibStep = 1;
  setFeedback("WCISNIJ LEWY", 5000);
}

void LearningEngine::setFeedback(const char* text, unsigned long durationMs) {
  strncpy(_state->feedbackText, text, sizeof(_state->feedbackText) - 1);
  _state->feedbackText[sizeof(_state->feedbackText) - 1] = '\0';
  _state->feedbackExpireMs = millis() + durationMs;
}

void LearningEngine::onNoteOn(uint8_t note, uint8_t velocity) {
  if (note >= 128) return;
  if (velocity == 0) {
    onNoteOff(note);
    return;
  }

  // Obsluga 2-krokowej kalibracji klawiatury
  if (_state->calibStep == 1) {
    _state->calibTempMin = note;
    _state->calibStep = 2;
    setFeedback("WCISNIJ PRAWY", 5000);
    return;
  } else if (_state->calibStep == 2) {
    if (note > _state->calibTempMin) {
      _state->midiStart = _state->calibTempMin;
      _state->numKeys   = (note - _state->calibTempMin) + 1;
      _state->calibStep = 0;
      setFeedback("KALIBRACJA OK!", 1200);
    }
    return;
  }

  _state->frame.activeKeys[note] = true;

  // TRYB LIVE: swobodna gra bez pliku MIDI + efekty SOLID / FADE / RIPPLE
  if (_state->gameMode == MODE_LIVE) {
    _state->frame.liveFade[note].active = false;
    if (_state->liveEffect == LIVE_RIPPLE) {
      uint8_t slot = 0;
      uint32_t oldest = _state->frame.liveRipples[0].startMs;
      for (uint8_t i = 0; i < 8; i++) {
        if (!_state->frame.liveRipples[i].active) {
          slot = i;
          break;
        }
        if (_state->frame.liveRipples[i].startMs < oldest) {
          oldest = _state->frame.liveRipples[i].startMs;
          slot = i;
        }
      }
      _state->frame.liveRipples[slot].active     = true;
      _state->frame.liveRipples[slot].note       = note;
      _state->frame.liveRipples[slot].startMs    = millis();
      _state->frame.liveRipples[slot].durationMs = RIPPLE_DURATION_MS;
    }
    setFeedback("TRYB LIVE", 400);
    return;
  }

  // Znajdz pierwsza nietrafiona nute
  int nextIdx = -1;
  for (uint16_t i = 0; i < _noteCount; i++) {
    if (!_notes[i].hit) {
      nextIdx = i;
      break;
    }
  }

  if (_state->gameMode == MODE_FLOW) {
    bool matched = false;
    for (uint16_t i = 0; i < _noteCount; i++) {
      if (!_notes[i].hit && _notes[i].note == note) {
        float diff = fabsf(_virtualTime - _notes[i].startTime);
        if (diff < 0.15f) {
          _notes[i].hit = true;
          _heldNoteIdx[note] = i;
          _state->score += 100;
          setFeedback("PERFECT!");
          matched = true;
          break;
        } else if (diff < 0.30f) {
          _notes[i].hit = true;
          _heldNoteIdx[note] = i;
          _state->score += 50;
          setFeedback("GOOD!");
          matched = true;
          break;
        }
      }
    }
    if (!matched) {
      _wrongExpireMs[note] = millis() + 400;
      setFeedback("MISS!");
    }
  } else { // MODE_WAIT
    if (nextIdx >= 0 && _notes[nextIdx].note == note) {
      _notes[nextIdx].hit = true;
      _heldNoteIdx[note] = nextIdx;
      _state->score += 100;
      setFeedback("HIT!");
    } else {
      _wrongExpireMs[note] = millis() + 400;
      setFeedback("WRONG KEY!");
    }
  }
}

void LearningEngine::onNoteOff(uint8_t note) {
  if (note >= 128) return;
  _state->frame.activeKeys[note] = false;

  if (_state->gameMode == MODE_LIVE) {
    if (_state->liveEffect == LIVE_FADE) {
      _state->frame.liveFade[note].active    = true;
      _state->frame.liveFade[note].releaseMs = millis();
    }
    return;
  }

  int16_t idx = _heldNoteIdx[note];
  if (idx >= 0) {
    _heldNoteIdx[note] = -1;
    handleRelease(note, idx);
  }
}

void LearningEngine::handleRelease(uint8_t note, int16_t songIdx) {
  const SongNote& n = _notes[songIdx];
  float endTime = n.startTime + n.duration;
  float tolerance = max(EARLY_MIN_S, EARLY_FRACTION * n.duration);

  if ((endTime - _virtualTime) > tolerance) {
    _earlyExpireMs[note] = millis() + 500;
    setFeedback("ZA WCZESNIE!");
  } else if ((_virtualTime - endTime) > OVERTIME_BLINK_AFTER_S) {
    setFeedback("ZA DLUGO!");
  } else {
    _state->score += HOLD_POINTS;
    setFeedback("HOLD OK!");
  }
}

void LearningEngine::update(float dt) {
  if (_state->calibStep > 0) {
    memset(&_state->frame, 0, sizeof(RenderFrameData));
    _state->frame.hintNote = -1;
    return;
  }

  // TRYB LIVE: brak partytury, brak oczekiwania i brak podpowiedzi
  if (_state->gameMode == MODE_LIVE) {
    _state->isWaiting = false;
    _state->songFinished = false;
    memset(_state->frame.wrongKeys, 0, sizeof(_state->frame.wrongKeys));
    memset(_state->frame.earlyKeys, 0, sizeof(_state->frame.earlyKeys));
    memset(_state->frame.upcomingKeys, 0, sizeof(_state->frame.upcomingKeys));
    _state->frame.heldCount = 0;
    _state->frame.hintNote = -1;

    uint32_t nowMs = millis();
    for (uint8_t r = 0; r < 8; r++) {
      if (_state->frame.liveRipples[r].active) {
        if (nowMs - _state->frame.liveRipples[r].startMs >= _state->frame.liveRipples[r].durationMs) {
          _state->frame.liveRipples[r].active = false;
        }
      }
    }
    return;
  }

  int nextIdx = -1;
  for (uint16_t i = 0; i < _noteCount; i++) {
    if (!_notes[i].hit) {
      nextIdx = i;
      break;
    }
  }

  if (nextIdx == -1 && _noteCount > 0) {
    _state->songFinished = true;
  }

  bool waiting = false;
  if (_state->gameMode == MODE_WAIT && nextIdx >= 0) {
    if (_virtualTime >= _notes[nextIdx].startTime) {
      waiting = true;
      _virtualTime = _notes[nextIdx].startTime;
    }
  }
  _state->isWaiting = waiting;

  if (!waiting) {
    _virtualTime += dt;
  }

  buildFrameData(nextIdx);
}

void LearningEngine::buildFrameData(int nextIdx) {
  unsigned long now = millis();
  RenderFrameData& f = _state->frame;

  memset(f.wrongKeys, 0, sizeof(f.wrongKeys));
  memset(f.earlyKeys, 0, sizeof(f.earlyKeys));
  memset(f.upcomingKeys, 0, sizeof(f.upcomingKeys));
  f.heldCount = 0;

  for (int i = 0; i < 128; i++) {
    if (_wrongExpireMs[i] > now) f.wrongKeys[i] = true;
    if (_earlyExpireMs[i] > now) f.earlyKeys[i] = true;
  }

  if (nextIdx >= 0) {
    f.hintNote = _notes[nextIdx].note;
    f.hintCls  = _notes[nextIdx].durClass;
  } else {
    f.hintNote = -1;
  }

  for (uint16_t i = 0; i < _noteCount; i++) {
    if (!_notes[i].hit && (int)i != nextIdx) {
      float timeUntil = _notes[i].startTime - _virtualTime;
      if (timeUntil > 0.0f && timeUntil <= _previewWindow) {
        uint8_t n = _notes[i].note;
        if (n < 128) {
          f.upcomingKeys[n] = true;
          f.upcomingCls[n]  = _notes[i].durClass;
        }
      }
    }
  }

  for (int key = 0; key < 128; key++) {
    int16_t sIdx = _heldNoteIdx[key];
    if (sIdx >= 0 && f.heldCount < 16) {
      const SongNote& n = _notes[sIdx];
      float elapsed = _virtualTime - n.startTime;

      HeldNoteVisual& hv = f.heldNotes[f.heldCount++];
      hv.note = key;

      if (elapsed < n.duration) {
        float phase = (elapsed <= 0.0f) ? 0.0f : (fmodf(elapsed, _beatDuration) / _beatDuration);
        hv.state    = HOLD_STATE_HOLD;
        hv.phasePct = (uint8_t)constrain((int)(phase * 100.0f), 0, 100);
      } else {
        float over = elapsed - n.duration;
        if (over < RELEASE_FLASH_S) {
          hv.state = HOLD_STATE_RELEASE_NOW;
        } else if (over < OVERTIME_BLINK_AFTER_S) {
          hv.state = HOLD_STATE_OVER_QUIET;
        } else {
          hv.state = HOLD_STATE_OVER_BLINK;
        }
        hv.phasePct = 0;
      }
    }
  }
}
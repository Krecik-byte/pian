#include "learning_engine.h"
#include <math.h>
#include <string.h>

static constexpr float    EARLY_TOLERANCE_S      = 0.25f;
static constexpr float    LATE_TOLERANCE_S       = 0.30f;
static constexpr float    GOOD_WINDOW_S          = 0.12f;
static constexpr float    WAIT_FAST_MAX_S        = 0.35f;
static constexpr float    CHORD_TIME_TOL_S       = 0.03f;
static constexpr uint8_t  HAND_SPLIT_MIDI        = 60; // C4: ponizej LEWA, od C4 w gore PRAWA

static constexpr float    RELEASE_TOLERANCE_S    = 0.22f;
static constexpr float    RELEASE_BLINK_MAX_S    = 0.45f;
static constexpr float    OVERTIME_BLINK_AFTER_S = 2.00f;

static constexpr uint16_t WRONG_FLASH_MS         = 220;
static constexpr uint16_t EARLY_FLASH_MS         = 280;

static constexpr int32_t  PTS_HIT_FAST           = 100;
static constexpr int32_t  PTS_HIT_LATE           = 50;
static constexpr int32_t  PTS_GOOD               = 75;
static constexpr int32_t  PTS_HOLD_FULL          = 50;
static constexpr int32_t  PTS_HOLD_PARTIAL       = 25;

void LearningEngine::begin(SystemState* state) {
  _state = state;
  loadDefaultSong();
  resetSong();
}

void LearningEngine::loadDefaultSong() {
  static const SongNote demo[] = {
    {60, 0.50f, 0.45f, 0, 95,  false},
    {62, 1.05f, 0.45f, 0, 85,  false},
    {64, 1.60f, 0.45f, 0, 90,  false},
    {65, 2.15f, 0.45f, 0, 85,  false},
    {67, 2.70f, 0.90f, 0, 110, false},
    {67, 3.70f, 0.90f, 0, 95,  false},
    {69, 4.70f, 0.45f, 0, 105, false},
    {69, 5.20f, 0.45f, 0, 80,  false},
    {69, 5.70f, 0.45f, 0, 90,  false},
    {69, 6.20f, 0.45f, 0, 80,  false},
    {67, 6.70f, 1.10f, 0, 112, false},
    {65, 7.90f, 0.45f, 0, 100, false},
    {65, 8.40f, 0.45f, 0, 85,  false},
    {65, 8.90f, 0.45f, 0, 90,  false},
    {65, 9.40f, 0.45f, 0, 80,  false},
    {64, 9.90f, 0.90f, 0, 105, false},
    {64, 10.90f, 0.90f, 0, 90, false},
    {62, 11.90f, 0.45f, 0, 100, false},
    {62, 12.40f, 0.45f, 0, 85,  false},
    {62, 12.90f, 0.45f, 0, 90,  false},
    {62, 13.40f, 0.45f, 0, 80,  false},
    {60, 13.90f, 1.20f, 0, 115, false}
  };
  _noteCount = sizeof(demo) / sizeof(demo[0]);
  memcpy(_notes, demo, sizeof(demo));
  _beatDuration = 0.50f;
  computeDurationClasses();
  computeSongDuration();
}

bool LearningEngine::loadCustomSong(const SongNote* notes, uint16_t count, float beatDuration) {
  if (!notes || count == 0 || count > 128) return false;
  memcpy(_notes, notes, count * sizeof(SongNote));
  _noteCount = count;
  _beatDuration = (beatDuration > 0.05f && beatDuration < 5.0f) ? beatDuration : 0.50f;
  computeDurationClasses();
  computeSongDuration();
  resetSong();
  setFeedback("NOWY UTWOR!", 1200);
  return true;
}

uint16_t LearningEngine::getBpm() const {
  float safeBeat = max(0.05f, _beatDuration);
  uint16_t bpm = (uint16_t)lroundf(60.0f / safeBeat);
  return (uint16_t)constrain((int)bpm, 50, 200);
}

void LearningEngine::setBpm(uint16_t bpm) {
  uint16_t clamped = (uint16_t)constrain((int)bpm, 50, 200);
  float oldBeat = max(0.05f, _beatDuration);
  float newBeat = 60.0f / (float)clamped;
  float ratio   = newBeat / oldBeat;

  for (uint16_t i = 0; i < _noteCount; i++) {
    _notes[i].startTime *= ratio;
    _notes[i].duration  *= ratio;
  }
  for (uint8_t i = 0; i < 16; i++) {
    if (_held[i].active) {
      _held[i].expectedEnd *= ratio;
      _held[i].beatDuration = newBeat;
    }
  }

  _virtualTime  *= ratio;
  _waitElapsedS *= ratio;
  _beatDuration  = newBeat;

  computeDurationClasses();
  computeSongDuration();

  char msg[18];
  snprintf(msg, sizeof(msg), "BPM: %u", (unsigned)clamped);
  setFeedback(msg, 800);
}

void LearningEngine::computeDurationClasses() {
  float b = max(0.05f, _beatDuration);
  for (uint16_t i = 0; i < _noteCount; i++) {
    float ratio = _notes[i].duration / b;
    if (ratio < 0.65f)      _notes[i].durClass = 0;
    else if (ratio < 1.25f) _notes[i].durClass = 1;
    else if (ratio < 2.25f) _notes[i].durClass = 2;
    else                    _notes[i].durClass = 3;
  }
}

void LearningEngine::computeSongDuration() {
  float maxEnd = 2.0f;
  for (uint16_t i = 0; i < _noteCount; i++) {
    float endT = _notes[i].startTime + _notes[i].duration;
    if (endT > maxEnd) maxEnd = endT;
  }
  _songDuration = maxEnd + 1.0f;
}

void LearningEngine::resetSong() {
  for (uint16_t i = 0; i < _noteCount; i++) {
    _notes[i].hit = false;
  }
  for (uint8_t i = 0; i < 16; i++) {
    _held[i].active = false;
  }
  _virtualTime  = 0.0f;
  _waitElapsedS = 0.0f;
  _lastTickMs   = millis();
  _running      = (_state->gameMode != MODE_LIVE);

  if (_state) {
    _state->score        = 0;
    _state->isWaiting    = false;
    _state->songFinished = false;
    _state->handHint[0]  = '\0';
    setFeedback("GOTOWY", 800);
  }
}

void LearningEngine::startCalibration() {
  if (!_state) return;
  _state->calibStep = 1;
  _running = false;
  _state->isWaiting = false;
  _state->handHint[0] = '\0';
  setFeedback("KALIBRACJA...", 2000);
}

void LearningEngine::setFeedback(const char* text, uint16_t durationMs) {
  if (!_state) return;
  strncpy(_state->feedbackText, text, sizeof(_state->feedbackText) - 1);
  _state->feedbackText[sizeof(_state->feedbackText) - 1] = '\0';
  _state->feedbackExpireMs = millis() + durationMs;
}

int LearningEngine::findFirstUnhitNoteIndex() const {
  for (uint16_t i = 0; i < _noteCount; i++) {
    if (!_notes[i].hit) return (int)i;
  }
  return -1;
}

bool LearningEngine::isInCurrentGroup(uint16_t idx, int anchorIdx) const {
  if (anchorIdx < 0 || idx >= _noteCount) return false;
  return fabsf(_notes[idx].startTime - _notes[anchorIdx].startTime) <= CHORD_TIME_TOL_S;
}

static uint8_t computeFingerForNote(const SongNote* notes, uint16_t noteCount, int anchorIdx, uint16_t targetIdx) {
  if (!notes || anchorIdx < 0 || targetIdx >= noteCount) return 1;
  uint8_t targetNote = notes[targetIdx].note;
  bool targetLeft = (targetNote < HAND_SPLIT_MIDI);

  uint8_t rank = 1;
  for (uint16_t i = (uint16_t)anchorIdx; i < noteCount; i++) {
    if (fabsf(notes[i].startTime - notes[anchorIdx].startTime) > CHORD_TIME_TOL_S) break;
    if (notes[i].hit) continue;
    bool iLeft = (notes[i].note < HAND_SPLIT_MIDI);
    if (iLeft == targetLeft && notes[i].note < targetNote) {
      rank++;
    }
  }
  return (uint8_t)constrain((int)rank, 1, 5);
}

void LearningEngine::updateHandHint(int anchorIdx) {
  if (!_state || anchorIdx < 0) {
    if (_state) _state->handHint[0] = '\0';
    return;
  }

  bool hasLeft  = false;
  bool hasRight = false;

  for (uint16_t i = (uint16_t)anchorIdx; i < _noteCount; i++) {
    if (!isInCurrentGroup(i, anchorIdx)) break;
    if (_notes[i].hit) continue;
    if (_notes[i].note < HAND_SPLIT_MIDI) hasLeft = true;
    else                                  hasRight = true;
  }

  if (hasLeft && hasRight) {
    strncpy(_state->handHint, "LEWA + PRAWA", sizeof(_state->handHint) - 1);
  } else if (hasLeft) {
    strncpy(_state->handHint, "LEWA", sizeof(_state->handHint) - 1);
  } else if (hasRight) {
    strncpy(_state->handHint, "PRAWA", sizeof(_state->handHint) - 1);
  } else {
    _state->handHint[0] = '\0';
  }
  _state->handHint[sizeof(_state->handHint) - 1] = '\0';
}

void LearningEngine::update() {
  uint32_t now = millis();
  float dt = (now - _lastTickMs) / 1000.0f;
  _lastTickMs = now;
  update(dt);
}

void LearningEngine::update(float dt) {
  uint32_t now = millis();
  _lastTickMs = now;
  if (dt < 0.0f) dt = 0.0f;
  if (dt > 0.1f) dt = 0.1f;

  if (_state->calibStep > 0) {
    _state->isWaiting = false;
    _state->handHint[0] = '\0';
    buildFrameData(now);
    return;
  }

  if (_state->gameMode == MODE_LIVE) {
    _state->isWaiting = false;
    _state->handHint[0] = '\0';
    buildFrameData(now);
    return;
  }

  int anchorIdx = findFirstUnhitNoteIndex();
  updateHandHint(anchorIdx);

  if (_running && !_state->songFinished) {
    bool holdClock = false;
    if (_state->gameMode == MODE_WAIT && anchorIdx >= 0) {
      if (_virtualTime >= _notes[anchorIdx].startTime) {
        holdClock = true;
      }
    }

    if (holdClock) {
      _state->isWaiting = true;
      _waitElapsedS += dt;
    } else {
      _state->isWaiting = false;
      _waitElapsedS = 0.0f;
      _virtualTime += dt;
    }

    if (_state->gameMode == MODE_FLOW) {
      for (uint16_t i = 0; i < _noteCount; i++) {
        if (!_notes[i].hit && (_virtualTime > _notes[i].startTime + LATE_TOLERANCE_S)) {
          _notes[i].hit = true;
          setFeedback("MISS!", 650);
        }
      }
    }

    if (_virtualTime >= _songDuration) {
      _state->songFinished = true;
      _state->isWaiting = false;
      _state->handHint[0] = '\0';
      _running = false;
      setFeedback("KONIEC UTWORU", 2500);
    }
  }

  bool allowHold = (_state->cuePreset != CUE_SIMPLE) && _state->holdCueEnabled;
  for (uint8_t i = 0; i < 16; i++) {
    if (_held[i].active && !_held[i].overtimeLogged) {
      if (allowHold && _virtualTime > _held[i].expectedEnd + OVERTIME_BLINK_AFTER_S) {
        _held[i].overtimeLogged = true;
        setFeedback("PUSZCZ NUTE!", 700);
      }
    }
  }

  buildFrameData(now);
}

void LearningEngine::onNoteOn(uint8_t note, uint8_t velocity) {
  if (note >= 128) return;
  if (velocity == 0) {
    onNoteOff(note);
    return;
  }

  _pressedKeys[note] = true;

  if (_state->calibStep > 0) {
    handleCalibrationNoteOn(note);
    return;
  }

  if (_state->gameMode == MODE_LIVE) {
    handleLiveNoteOn(note);
  } else {
    handleGameNoteOn(note);
  }
}

void LearningEngine::onNoteOff(uint8_t note) {
  if (note >= 128) return;
  _pressedKeys[note] = false;

  if (_state->gameMode == MODE_LIVE) {
    handleLiveNoteOff(note);
  } else {
    handleGameNoteOff(note);
  }
}

void LearningEngine::handleCalibrationNoteOn(uint8_t note) {
  if (_state->calibStep == 1) {
    _state->calibTempMin = note;
    _state->calibStep = 2;
    setFeedback("TERAZ PRAWY", 1500);
  } else if (_state->calibStep == 2) {
    uint8_t minN = _state->calibTempMin;
    uint8_t maxN = note;
    if (maxN < minN) {
      uint8_t tmp = minN;
      minN = maxN;
      maxN = tmp;
    }
    _state->midiStart = minN;
    _state->numKeys   = (uint8_t)constrain((int)maxN - (int)minN + 1, 12, 128);
    _state->calibStep = 0;
    resetSong();
    setFeedback("SKALIBROWANO!", 1400);
  }
}

void LearningEngine::handleLiveNoteOn(uint8_t note) {
  uint32_t now = millis();
  _state->frame.liveFade[note].active = false;
  if (_state->liveEffect == LIVE_RIPPLE) {
    triggerLiveRipple(note, now);
  }
}

void LearningEngine::handleLiveNoteOff(uint8_t note) {
  uint32_t now = millis();
  if (_state->liveEffect == LIVE_FADE) {
    _state->frame.liveFade[note].active    = true;
    _state->frame.liveFade[note].releaseMs = now;
  }
}

void LearningEngine::handleGameNoteOn(uint8_t note) {
  if (_state->songFinished) return;

  uint32_t now = millis();
  int anchorIdx = findFirstUnhitNoteIndex();
  if (anchorIdx < 0) return;

  int matchedIdx = -1;
  float bestDiff = 999.0f;

  for (uint16_t i = (uint16_t)anchorIdx; i < _noteCount; i++) {
    if (_notes[i].hit) continue;
    if (_notes[i].note == note) {
      float diff = fabsf(_virtualTime - _notes[i].startTime);
      if (isInCurrentGroup(i, anchorIdx) || diff <= LATE_TOLERANCE_S) {
        if (diff < bestDiff) {
          bestDiff = diff;
          matchedIdx = (int)i;
        }
      }
    }
    if (!isInCurrentGroup(i, anchorIdx) && _notes[i].startTime > _notes[anchorIdx].startTime + LATE_TOLERANCE_S) {
      break;
    }
  }

  if (matchedIdx >= 0) {
    _notes[matchedIdx].hit = true;
    float expEnd = _notes[matchedIdx].startTime + _notes[matchedIdx].duration;
    registerHeldNote(note, expEnd, _beatDuration, now);

    if (_state->gameMode == MODE_WAIT) {
      if (_waitElapsedS <= WAIT_FAST_MAX_S) {
        _state->score += PTS_HIT_FAST;
        setFeedback("HIT!", 650);
      } else {
        _state->score += PTS_HIT_LATE;
        setFeedback("LATE!", 650);
      }
      _waitElapsedS = 0.0f;
    } else {
      if (bestDiff <= GOOD_WINDOW_S) {
        _state->score += PTS_HIT_FAST;
        setFeedback("PERFECT!", 650);
      } else {
        _state->score += PTS_GOOD;
        setFeedback("GOOD!", 650);
      }
    }
    updateHandHint(findFirstUnhitNoteIndex());
    return;
  }

  for (uint16_t i = (uint16_t)anchorIdx; i < _noteCount; i++) {
    if (!_notes[i].hit && _notes[i].note == note) {
      float dtEarly = _notes[i].startTime - _virtualTime;
      if (dtEarly > 0.0f && dtEarly <= EARLY_TOLERANCE_S) {
        _earlyExpireMs[note] = now + EARLY_FLASH_MS;
        setFeedback("ZA WCZESNIE!", 650);
        return;
      }
    }
  }

  _wrongExpireMs[note] = now + WRONG_FLASH_MS;
  setFeedback("WRONG KEY!", 550);
}

void LearningEngine::handleGameNoteOff(uint8_t note) {
  int slot = -1;
  for (uint8_t i = 0; i < 16; i++) {
    if (_held[i].active && _held[i].note == note) {
      slot = (int)i;
      break;
    }
  }
  if (slot < 0) return;

  float expectedEnd = _held[slot].expectedEnd;
  clearHeldNote(note);

  if (_state && (_state->cuePreset == CUE_SIMPLE || !_state->holdCueEnabled)) {
    return;
  }

  float delta = _virtualTime - expectedEnd;
  if (delta < -RELEASE_TOLERANCE_S) {
    _state->score += PTS_HOLD_PARTIAL;
    setFeedback("ZA WCZESNIE! +25", 700);
  } else if (delta > RELEASE_BLINK_MAX_S) {
    _state->score += PTS_HOLD_PARTIAL;
    setFeedback("ZA DLUGO! +25", 700);
  } else {
    _state->score += PTS_HOLD_FULL;
    setFeedback("HOLD OK!", 600);
  }
}

void LearningEngine::registerHeldNote(uint8_t note, float expectedEnd, float beatDur, uint32_t nowMs) {
  for (uint8_t i = 0; i < 16; i++) {
    if (_held[i].active && _held[i].note == note) {
      _held[i].expectedEnd  = expectedEnd;
      _held[i].beatDuration = beatDur;
      _held[i].hitTimeMs    = nowMs;
      _held[i].overtimeLogged = false;
      return;
    }
  }
  for (uint8_t i = 0; i < 16; i++) {
    if (!_held[i].active) {
      _held[i].active       = true;
      _held[i].note         = note;
      _held[i].expectedEnd  = expectedEnd;
      _held[i].beatDuration = beatDur;
      _held[i].hitTimeMs    = nowMs;
      _held[i].overtimeLogged = false;
      return;
    }
  }
}

void LearningEngine::clearHeldNote(uint8_t note) {
  for (uint8_t i = 0; i < 16; i++) {
    if (_held[i].active && _held[i].note == note) {
      _held[i].active = false;
    }
  }
}

void LearningEngine::triggerLiveRipple(uint8_t note, uint32_t nowMs) {
  LiveRippleVisual& r = _state->frame.liveRipples[_rippleCursor];
  r.active     = true;
  r.note       = note;
  r.startMs    = nowMs;
  r.durationMs = 450;
  _rippleCursor = (_rippleCursor + 1) % 8;
}

void LearningEngine::buildFrameData(uint32_t nowMs) {
  RenderFrameData& f = _state->frame;

  memset(f.activeKeys,   0, sizeof(f.activeKeys));
  memset(f.wrongKeys,    0, sizeof(f.wrongKeys));
  memset(f.earlyKeys,    0, sizeof(f.earlyKeys));
  memset(f.upcomingKeys, 0, sizeof(f.upcomingKeys));
  memset(f.upcomingCls,  0, sizeof(f.upcomingCls));
  for (int n = 0; n < 128; n++) {
    f.upcomingVel[n] = 90;
    f.upcomingFin[n] = 1;
  }
  f.hintNote   = -1;
  f.hintCls    = 0;
  f.hintVel    = 90;
  f.hintFinger = 1;
  f.nextNote   = -1;
  f.heldCount  = 0;

  for (int n = 0; n < 128; n++) {
    if (_pressedKeys[n]) f.activeKeys[n] = true;
    if (_wrongExpireMs[n] > nowMs) f.wrongKeys[n] = true;
    if (_earlyExpireMs[n] > nowMs) f.earlyKeys[n] = true;
  }

  for (uint8_t s = 0; s < 8; s++) {
    if (f.liveRipples[s].active && (nowMs - f.liveRipples[s].startMs >= f.liveRipples[s].durationMs)) {
      f.liveRipples[s].active = false;
    }
  }

  if (_state->gameMode == MODE_LIVE) {
    for (int n = 0; n < 128; n++) {
      if (f.liveFade[n].active && (nowMs - f.liveFade[n].releaseMs >= _state->liveFadeMs)) {
        f.liveFade[n].active = false;
      }
    }
    return;
  }

  int anchorIdx = findFirstUnhitNoteIndex();
  if (anchorIdx >= 0 && !_state->songFinished) {
    f.hintNote   = _notes[anchorIdx].note;
    f.hintCls    = _notes[anchorIdx].durClass;
    f.hintVel    = _notes[anchorIdx].velocity;
    f.hintFinger = computeFingerForNote(_notes, _noteCount, anchorIdx, (uint16_t)anchorIdx);

    for (uint16_t i = (uint16_t)anchorIdx; i < _noteCount; i++) {
      if (!isInCurrentGroup(i, anchorIdx)) {
        if (!_notes[i].hit && f.nextNote < 0) {
          f.nextNote = _notes[i].note;
        }
        break;
      }
      if (!_notes[i].hit && i != (uint16_t)anchorIdx) {
        uint8_t k = _notes[i].note;
        f.upcomingKeys[k] = true;
        f.upcomingCls[k]  = _notes[i].durClass;
        f.upcomingVel[k]  = _notes[i].velocity;
        f.upcomingFin[k]  = computeFingerForNote(_notes, _noteCount, anchorIdx, i);
      }
    }

    for (uint16_t i = (uint16_t)anchorIdx; i < _noteCount; i++) {
      if (isInCurrentGroup(i, anchorIdx)) continue;
      float dtStart = _notes[i].startTime - _virtualTime;
      if (dtStart > 0.0f && dtStart <= 2.0f) {
        uint8_t k = _notes[i].note;
        f.upcomingKeys[k] = true;
        f.upcomingCls[k]  = _notes[i].durClass;
        f.upcomingVel[k]  = _notes[i].velocity;
        f.upcomingFin[k]  = 1;
      }
    }
  }

  if (_state->cuePreset == CUE_SIMPLE || !_state->holdCueEnabled) {
    return;
  }

  float beatSec = max(0.15f, _beatDuration);
  for (uint8_t i = 0; i < 16; i++) {
    if (!_held[i].active) continue;
    if (f.heldCount >= 16) break;

    float overTime = _virtualTime - _held[i].expectedEnd;
    uint8_t st = HOLD_STATE_HOLD;
    if (overTime > OVERTIME_BLINK_AFTER_S) {
      st = HOLD_STATE_OVER_BLINK;
    } else if (overTime > RELEASE_BLINK_MAX_S) {
      st = HOLD_STATE_OVER_QUIET;
    } else if (overTime > 0.0f) {
      st = HOLD_STATE_RELEASE_NOW;
    }

    float elapsed = max(0.0f, _virtualTime - (_held[i].expectedEnd - _beatDuration));
    float phase   = fmodf(elapsed, beatSec) / beatSec;
    uint8_t phasePct = (uint8_t)constrain((int)(phase * 100.0f), 0, 100);

    f.heldNotes[f.heldCount].note     = _held[i].note;
    f.heldNotes[f.heldCount].state    = st;
    f.heldNotes[f.heldCount].phasePct = phasePct;
    f.heldCount++;
  }
}
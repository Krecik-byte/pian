#pragma once
#include <Arduino.h>
#include "config.h"

struct ActiveHeldNote {
  bool     active       = false;
  uint8_t  note         = 0;
  float    expectedEnd  = 0.0f;
  float    beatDuration = 0.5f;
  uint32_t hitTimeMs    = 0;
  bool     overtimeLogged = false;
};

class LearningEngine {
public:
  void begin(SystemState* state);
  void update();
  void update(float dt);

  void onNoteOn(uint8_t note, uint8_t velocity);
  void onNoteOff(uint8_t note);

  void resetSong();
  void startCalibration();
  bool loadCustomSong(const SongNote* notes, uint16_t count, float beatDuration);

  uint16_t getBpm() const;
  void setBpm(uint16_t bpm);

private:
  SystemState* _state = nullptr;

  SongNote _notes[128];
  uint16_t _noteCount    = 0;
  float    _beatDuration = 0.5f;
  float    _songDuration = 0.0f;

  bool          _running       = false;
  float         _virtualTime   = 0.0f;
  float         _waitElapsedS  = 0.0f;
  unsigned long _lastTickMs    = 0;

  bool          _pressedKeys[128]    = {false};
  unsigned long _wrongExpireMs[128]  = {0};
  unsigned long _earlyExpireMs[128]  = {0};

  ActiveHeldNote _held[16];
  uint8_t        _rippleCursor = 0;

  void loadDefaultSong();
  void computeDurationClasses();
  void computeSongDuration();
  int  findFirstUnhitNoteIndex() const;
  bool isInCurrentGroup(uint16_t idx, int anchorIdx) const;
  void updateHandHint(int anchorIdx);
  void setFeedback(const char* text, uint16_t durationMs = 900);

  void handleCalibrationNoteOn(uint8_t note);
  void handleLiveNoteOn(uint8_t note);
  void handleLiveNoteOff(uint8_t note);
  void handleGameNoteOn(uint8_t note);
  void handleGameNoteOff(uint8_t note);

  void registerHeldNote(uint8_t note, float expectedEnd, float beatDur, uint32_t nowMs);
  void clearHeldNote(uint8_t note);
  void triggerLiveRipple(uint8_t note, uint32_t nowMs);
  void buildFrameData(uint32_t nowMs);
};
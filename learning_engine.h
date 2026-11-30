#pragma once
#include <Arduino.h>
#include "config.h"

class LearningEngine {
public:
  void begin(SystemState* state);
  void resetSong();
  void startCalibration();
  bool loadCustomSong(const SongNote* notes, uint16_t count, float beatDuration);

  // Wywolywane przez parser MIDI (lub tryb testowy / WWW)
  void onNoteOn(uint8_t note, uint8_t velocity);
  void onNoteOff(uint8_t note);

  // Glowna aktualizacja logiki gry i podpowiedzi
  void update(float dt);

private:
  SystemState* _state = nullptr;

  static constexpr uint16_t MAX_SONG_NOTES = 128;
  SongNote _notes[MAX_SONG_NOTES];
  uint16_t _noteCount = 0;

  float _virtualTime  = 0.0f;
  float _beatDuration = 0.5f;   // 120 BPM domyslnie
  float _previewWindow = 1.2f;

  // Timery bledow i za wczesnego puszczenia (w ms z millis())
  unsigned long _wrongExpireMs[128] = {0};
  unsigned long _earlyExpireMs[128] = {0};

  // Trzymane aktualnie trafione nuty: indeks w tablicy _notes lub -1
  int16_t _heldNoteIdx[128];

  void loadBuiltinDemoSong();
  uint8_t computeDurationClass(float duration);
  void setFeedback(const char* text, unsigned long durationMs = 700);
  void handleRelease(uint8_t note, int16_t songIdx);
  void buildFrameData(int nextNoteIdx);
};
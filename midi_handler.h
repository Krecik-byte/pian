#pragma once
#include <Arduino.h>
#include "config.h"
#include "learning_engine.h"

class MidiHandler {
public:
  void begin(SystemState* state, LearningEngine* engine);
  void update();

private:
  SystemState*    _state  = nullptr;
  LearningEngine* _engine = nullptr;
};
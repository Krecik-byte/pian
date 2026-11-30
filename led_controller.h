#pragma once
#include <Arduino.h>
#include "config.h"

class LedController {
public:
  void begin(SystemState* state);
  void update();

private:
  SystemState* _state = nullptr;
  unsigned long _lastFrameMs = 0;

  int noteToLedIndex(uint8_t note);
  void setA(int idx, uint32_t color);
  void setB(int idx, uint32_t color);
  uint32_t scaleColor(uint32_t color, uint8_t scale);
  uint8_t beatBrightness(uint8_t phasePct);
  bool blinkOn(uint16_t halfPeriodMs);
  uint32_t getDurationColor(uint8_t cls);
};
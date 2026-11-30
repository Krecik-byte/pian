#pragma once
#include <Arduino.h>
#include "config.h"
#include "learning_engine.h"

class UiManager {
public:
  void begin(SystemState* state, LearningEngine* engine);
  void update();

private:
  enum ScreenState : uint8_t {
    SCREEN_SPLASH = 0,
    SCREEN_HOME,
    SCREEN_MENU,
    SCREEN_CALIB
  };

  struct Button {
    uint8_t pin;
    bool lastReading;
    bool stableState;
    unsigned long lastDebounceTime;
  };

  SystemState*    _state  = nullptr;
  LearningEngine* _engine = nullptr;
  ScreenState     _screen = SCREEN_SPLASH;

  uint8_t _menuIndex = 0;
  bool    _editMode  = false;
  unsigned long _splashStartMs = 0;
  unsigned long _lastRenderMs  = 0;

  Button _btnUp, _btnDown, _btnOk, _btnBack;

  void initButton(Button& btn, uint8_t pin);
  bool readButtonPress(Button& btn);
  void handleInput();

  void renderSplash();
  void renderHome();
  void renderMenu();
  void renderCalib();
};
#include "ui_manager.h"
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

static Adafruit_SH1106G display(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);

static constexpr unsigned long DEBOUNCE_MS      = 35;
static constexpr unsigned long SPLASH_MS        = 1600;
static constexpr unsigned long UI_REFRESH_MS    = 60;
static constexpr uint8_t MENU_ITEMS_COUNT       = 8;

static const char* getModeLabel(uint8_t mode) {
  switch (mode) {
    case MODE_WAIT: return "WAIT";
    case MODE_FLOW: return "FLOW";
    case MODE_LIVE: return "LIVE";
    default:        return "WAIT";
  }
}

static const char* getLiveEffectLabel(uint8_t eff) {
  switch (eff) {
    case LIVE_SOLID:  return "SOLID";
    case LIVE_FADE:   return "FADE";
    case LIVE_RIPPLE: return "RIPPLE";
    default:          return "SOLID";
  }
}

void UiManager::begin(SystemState* state, LearningEngine* engine) {
  _state  = state;
  _engine = engine;

  initButton(_btnUp,   PIN_BTN_UP);
  initButton(_btnDown, PIN_BTN_DOWN);
  initButton(_btnOk,   PIN_BTN_OK);
  initButton(_btnBack, PIN_BTN_BACK);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCK);
  Wire.setClock(100000);

  if (!display.begin(OLED_ADDRESS, true)) {
    Serial.println("[UI] BLAD: Brak ekranu SH1106!");
    return;
  }

  _splashStartMs = millis();
  _screen = SCREEN_SPLASH;
}

void UiManager::initButton(Button& btn, uint8_t pin) {
  btn.pin = pin;
  pinMode(pin, INPUT_PULLUP);
  btn.lastReading = HIGH;
  btn.stableState = HIGH;
  btn.lastDebounceTime = 0;
}

bool UiManager::readButtonPress(Button& btn) {
  bool reading = digitalRead(btn.pin);
  if (reading != btn.lastReading) btn.lastDebounceTime = millis();
  btn.lastReading = reading;

  if ((millis() - btn.lastDebounceTime) > DEBOUNCE_MS) {
    if (reading != btn.stableState) {
      btn.stableState = reading;
      if (btn.stableState == LOW) return true;
    }
  }
  return false;
}

void UiManager::update() {
  unsigned long now = millis();

  if (_screen == SCREEN_SPLASH) {
    if (now - _splashStartMs >= SPLASH_MS) {
      _screen = SCREEN_HOME;
    }
  } else {
    if (_screen == SCREEN_CALIB && _state->calibStep == 0) {
      _screen = SCREEN_HOME;
    }
    handleInput();
  }

  if (now - _lastRenderMs >= UI_REFRESH_MS) {
    _lastRenderMs = now;
    display.clearDisplay();
    switch (_screen) {
      case SCREEN_SPLASH: renderSplash(); break;
      case SCREEN_HOME:   renderHome();   break;
      case SCREEN_MENU:   renderMenu();   break;
      case SCREEN_CALIB:  renderCalib();  break;
    }
    display.display();
  }
}

void UiManager::handleInput() {
  bool up   = readButtonPress(_btnUp);
  bool down = readButtonPress(_btnDown);
  bool ok   = readButtonPress(_btnOk);
  bool back = readButtonPress(_btnBack);

  if (!up && !down && !ok && !back) return;

  if (_screen == SCREEN_HOME) {
    if (ok) {
      _screen = SCREEN_MENU;
      _menuIndex = 0;
      _editMode = false;
    } else if (up) {
      _state->gameMode = (_state->gameMode + 1) % 3;
      if (_state->gameMode != MODE_LIVE) {
        _engine->resetSong();
      }
    } else if (down) {
      _engine->resetSong();
    }
    return;
  }

  if (_screen == SCREEN_CALIB) {
    if (back) {
      _state->calibStep = 0;
      _screen = SCREEN_MENU;
    }
    return;
  }

  if (_screen == SCREEN_MENU) {
    if (!_editMode) {
      if (up)   _menuIndex = (_menuIndex == 0) ? (MENU_ITEMS_COUNT - 1) : (_menuIndex - 1);
      if (down) _menuIndex = (_menuIndex + 1) % MENU_ITEMS_COUNT;
      if (back) _screen = SCREEN_HOME;
      if (ok) {
        if (_menuIndex == 6) {
          _engine->startCalibration();
          _screen = SCREEN_CALIB;
        } else if (_menuIndex == 7) {
          _engine->resetSong();
          _screen = SCREEN_HOME;
        } else {
          _editMode = true;
        }
      }
    } else {
      if (ok || back) {
        _editMode = false;
      } else if (up || down) {
        int dir = up ? 1 : -1;
        switch (_menuIndex) {
          case 0:
            _state->gameMode = (_state->gameMode + 3 + dir) % 3;
            if (_state->gameMode != MODE_LIVE) _engine->resetSong();
            break;
          case 1:
            _engine->setBpm((uint16_t)constrain((int)_engine->getBpm() + dir * 5, 50, 200));
            break;
          case 2:
            _state->backlightEnabled = !_state->backlightEnabled;
            break;
          case 3:
            _state->rgbEnabled = !_state->rgbEnabled;
            break;
          case 4:
            _state->ledBrightness = constrain((int)_state->ledBrightness + dir * 15, 10, 255);
            break;
          case 5:
            _state->liveEffect = (_state->liveEffect + 3 + dir) % 3;
            break;
        }
      }
    }
  }
}

void UiManager::renderSplash() {
  display.drawRect(0, 0, 128, 64, SH110X_WHITE);
  display.setTextColor(SH110X_WHITE);
  display.setTextSize(2);
  display.setCursor(10, 16);
  display.print("PIANO HERO");
  display.setTextSize(1);
  display.setCursor(18, 42);
  display.print("AUTONOMOUS ESP32");
}

void UiManager::renderHome() {
  display.setTextColor(SH110X_WHITE);
  display.setTextSize(1);

  display.setCursor(2, 2);
  display.print(_state->midiConnected ? "USB:OK" : "USB:--");

  display.setCursor(64, 2);
  display.print("TRYB:");
  display.print(getModeLabel(_state->gameMode));
  display.drawLine(0, 12, 127, 12, SH110X_WHITE);

  if (_state->gameMode == MODE_LIVE) {
    display.setTextSize(2);
    display.setCursor(14, 18);
    display.print("TRYB LIVE");
    display.setTextSize(1);
    display.setCursor(2, 39);
    display.print("EFEKT: ");
    display.print(getLiveEffectLabel(_state->liveEffect));
  } else {
    display.setCursor(2, 17);
    display.print("PKT:");
    display.setTextSize(2);
    display.setCursor(30, 15);
    display.print(_state->score);

    display.setTextSize(1);
    display.setCursor(2, 35);
    if (_state->songFinished) {
      display.print("KONIEC! [DOL]=RESTART");
    } else if (millis() < _state->feedbackExpireMs) {
      display.print("> ");
      display.print(_state->feedbackText);
    } else if (_state->isWaiting) {
      display.print("CZEKAM NA NUTE...");
    }

    if (_state->handHint[0] != '\0' && !_state->songFinished) {
      display.setCursor(2, 43);
      display.print("REKA: ");
      display.print(_state->handHint);
    }
  }

  display.drawLine(0, 51, 127, 51, SH110X_WHITE);
  display.setCursor(2, 54);
  display.print(_engine ? _engine->getBpm() : 120);
  display.print("BPM [OK]MENU");
}

void UiManager::renderMenu() {
  display.setTextColor(SH110X_WHITE);
  display.setTextSize(1);
  display.setCursor(2, 2);
  display.print(_editMode ? "ZMIEN WARTOSC" : "MENU PIANO HERO");
  display.drawLine(0, 12, 127, 12, SH110X_WHITE);

  const char* items[MENU_ITEMS_COUNT] = {
    "Tryb gry",
    "Tempo BPM",
    "Backlight",
    "Klawisze RGB",
    "Jasnosc LED",
    "Efekt LIVE",
    "Kalibracja",
    "Restart utworu"
  };

  uint8_t firstIdx = (_menuIndex >= 4) ? (_menuIndex - 3) : 0;
  for (uint8_t row = 0; row < 4; row++) {
    uint8_t i = firstIdx + row;
    int y = 16 + row * 12;
    bool sel = (i == _menuIndex);
    if (sel) {
      display.fillRect(0, y - 1, 128, 11, SH110X_WHITE);
      display.setTextColor(SH110X_BLACK);
    } else {
      display.setTextColor(SH110X_WHITE);
    }

    display.setCursor(4, y + 1);
    display.print(items[i]);

    display.setCursor(82, y + 1);
    switch (i) {
      case 0: display.print(getModeLabel(_state->gameMode)); break;
      case 1: display.print(_engine ? _engine->getBpm() : 120); break;
      case 2: display.print(_state->backlightEnabled ? "ON" : "OFF"); break;
      case 3: display.print(_state->rgbEnabled ? "ON" : "OFF"); break;
      case 4: display.print((_state->ledBrightness * 100) / 255); display.print("%"); break;
      case 5: display.print(getLiveEffectLabel(_state->liveEffect)); break;
      case 6: display.print("START"); break;
      case 7: display.print(">>"); break;
    }
  }
}

void UiManager::renderCalib() {
  display.setTextColor(SH110X_WHITE);
  display.setTextSize(1);
  display.setCursor(10, 4);
  display.print("KALIBRACJA KLAWIATURY");
  display.drawLine(0, 14, 127, 14, SH110X_WHITE);

  display.setCursor(4, 24);
  if (_state->calibStep == 1) {
    display.print("KROK 1: Wcisnij");
    display.setCursor(4, 36);
    display.print("skrajny LEWY klawisz");
  } else {
    display.print("KROK 2: Wcisnij");
    display.setCursor(4, 36);
    display.print("skrajny PRAWY klawisz");
  }

  display.setCursor(4, 52);
  display.print("[BACK] Anuluj");
}
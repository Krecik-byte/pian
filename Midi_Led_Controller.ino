#include "config.h"
#include "learning_engine.h"
#include "led_controller.h"
#include "ui_manager.h"
#include "midi_handler.h"
#include "web_portal.h"

SystemState    appState;
LearningEngine engine;
LedController  leds;
UiManager      ui;
MidiHandler    midi;
WebPortal      web;

unsigned long lastLoopMs = 0;

void setup() {
  Serial.begin(115200);
  engine.begin(&appState);
  leds.begin(&appState);
  ui.begin(&appState, &engine);
  midi.begin(&appState, &engine);
  web.begin(&appState, &engine);
  lastLoopMs = millis();
}

void loop() {
  unsigned long now = millis();
  float dt = (now - lastLoopMs) / 1000.0f;
  lastLoopMs = now;

  midi.update();
  web.update();
  engine.update(dt);
  leds.update();
  ui.update();
}
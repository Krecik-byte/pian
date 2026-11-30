#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include "config.h"
#include "learning_engine.h"

class WebPortal {
public:
  void begin(SystemState* state, LearningEngine* engine);
  void update();

private:
  SystemState*    _state  = nullptr;
  LearningEngine* _engine = nullptr;
  WebServer       _server{80};

  void handleRoot();
  void handleState();
  void handleControl();
  void handleUploadSong();
};
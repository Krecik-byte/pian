#pragma once
#include <Arduino.h>
#include "EspUsbHost.h"
#include "config.h"
#include "learning_engine.h"

struct QueuedMidiEvent {
  uint8_t status;
  uint8_t note;
  uint8_t velocity;
};

class MidiHandler {
public:
  void begin(SystemState* state, LearningEngine* engine);
  void update();

private:
  SystemState*    _state  = nullptr;
  LearningEngine* _engine = nullptr;
  EspUsbHost      _usb;

  // Kolejka zdarzen MIDI chroniona spinlockiem (USB task -> loop())
  static constexpr uint8_t MIDI_QUEUE_SIZE = 32;
  QueuedMidiEvent _queue[MIDI_QUEUE_SIZE];
  volatile uint8_t _qHead = 0;
  volatile uint8_t _qTail = 0;
  portMUX_TYPE _qMux = portMUX_INITIALIZER_UNLOCKED;

  // Zapasowy bufor MIDI po Serial (UART)
  uint8_t _midiComBuf[3] = {0};
  uint8_t _midiComIdx    = 0;

  void enqueueMidiEvent(uint8_t status, uint8_t note, uint8_t velocity);
  void drainMidiQueue();
  void pollSerialMidi();
};
#include "midi_handler.h"

void MidiHandler::begin(SystemState* state, LearningEngine* engine) {
  _state  = state;
  _engine = engine;

  _usb.onDeviceConnected([this](const EspUsbHostDeviceInfo& device) {
    Serial.print("[MIDI] Polaczono urzadzenie USB: ");
    espUsbHostPrint(device);
    if (_state) {
      _state->midiConnected = true;
    }
  });

  _usb.onDeviceDisconnected([this](const EspUsbHostDeviceInfo& device) {
    Serial.print("[MIDI] Odlaczono urzadzenie USB: ");
    espUsbHostPrint(device);
    if (_state) {
      _state->midiConnected = false;
    }
  });

  _usb.onMidiMessage([this](const EspUsbHostMidiMessage& message) {
    if (_state && !_state->midiConnected) {
      _state->midiConnected = true;
    }
    uint8_t type = message.status & 0xF0;
    if (type == 0x90 || type == 0x80) {
      enqueueMidiEvent(type, message.data1 & 0x7F, message.data2 & 0x7F);
    }
  });

  if (!_usb.begin()) {
    Serial.printf("[MIDI] Blad uruchomienia USB Host: %s\n", _usb.lastErrorName());
  } else {
    Serial.println("[MIDI] USB Host uruchomiony. Czekam na Korga EK-50...");
  }
}

void MidiHandler::enqueueMidiEvent(uint8_t status, uint8_t note, uint8_t velocity) {
  portENTER_CRITICAL(&_qMux);
  uint8_t nextHead = (_qHead + 1) % MIDI_QUEUE_SIZE;
  if (nextHead != _qTail) {
    _queue[_qHead] = {status, note, velocity};
    _qHead = nextHead;
  }
  portEXIT_CRITICAL(&_qMux);
}

void MidiHandler::drainMidiQueue() {
  if (!_engine) return;

  while (true) {
    QueuedMidiEvent ev;
    bool hasEvent = false;

    portENTER_CRITICAL(&_qMux);
    if (_qTail != _qHead) {
      ev = _queue[_qTail];
      _qTail = (_qTail + 1) % MIDI_QUEUE_SIZE;
      hasEvent = true;
    }
    portEXIT_CRITICAL(&_qMux);

    if (!hasEvent) break;

    if (ev.status == 0x90 && ev.velocity > 0) {
      _engine->onNoteOn(ev.note, ev.velocity);
    } else {
      // Zarowno status 0x80, jak i 0x90 z velocity == 0
      _engine->onNoteOff(ev.note);
    }
  }
}

void MidiHandler::update() {
  drainMidiQueue();
  pollSerialMidi();
}

void MidiHandler::pollSerialMidi() {
  while (Serial.available() > 0) {
    uint8_t b = Serial.read();

    if (b & 0x80) {
      if (b >= 0xF8) continue;
      _midiComBuf[0] = b;
      _midiComIdx = 1;
    } else if (_midiComIdx > 0 && _midiComIdx < 3) {
      _midiComBuf[_midiComIdx++] = b;

      if (_midiComIdx == 3) {
        _midiComIdx = 0;
        if (!_engine) continue;

        if (_state && !_state->midiConnected) {
          _state->midiConnected = true;
        }

        uint8_t status = _midiComBuf[0] & 0xF0;
        uint8_t note   = _midiComBuf[1] & 0x7F;
        uint8_t vel    = _midiComBuf[2] & 0x7F;

        if (status == 0x90) {
          _engine->onNoteOn(note, vel);
        } else if (status == 0x80) {
          _engine->onNoteOff(note);
        }
      }
    }
  }
}
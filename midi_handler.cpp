#include "midi_handler.h"
#include "usb/usb_host.h"

static usb_host_client_handle_t clientHdl = nullptr;
static usb_device_handle_t      devHdl    = nullptr;
static usb_transfer_t*          inXfer    = nullptr;
static uint8_t                  midiInEp  = 0;
static bool                     deviceReady = false;
static SystemState*             gState    = nullptr;
static LearningEngine*          gEngine   = nullptr;

// Bufor do skladania 3-bajtowych komunikatow MIDI z kabla USB COM (Serial)
static uint8_t                  midiComBuf[3];
static uint8_t                  midiComIdx = 0;

// Dekodowanie 4-bajtowych pakietow USB MIDI (CIN + Status + Data1 + Data2)
static void parseUsbMidiPacket(const uint8_t pkt[4]) {
  uint8_t cin    = pkt[0] & 0x0F;
  uint8_t status = pkt[1] & 0xF0;
  uint8_t note   = pkt[2] & 0x7F;
  uint8_t vel    = pkt[3] & 0x7F;

  if (!gEngine) return;

  if (cin == 0x09 || status == 0x90) {
    gEngine->onNoteOn(note, vel);
  } else if (cin == 0x08 || status == 0x80) {
    gEngine->onNoteOff(note);
  }
}

static void midiInCallback(usb_transfer_t* transfer) {
  if (transfer->status == USB_TRANSFER_STATUS_COMPLETED && transfer->actual_num_bytes >= 4) {
    for (int i = 0; i + 3 < transfer->actual_num_bytes; i += 4) {
      parseUsbMidiPacket(&transfer->data_buffer[i]);
    }
  }
  if (deviceReady && devHdl != nullptr) {
    usb_host_transfer_submit(transfer);
  }
}

static void clientEventCallback(const usb_host_client_event_msg_t* eventMsg, void* arg) {
  if (eventMsg->event == USB_HOST_CLIENT_EVENT_NEW_DEV) {
    Serial.printf("[MIDI] Wykryto urzadzenie USB (adres: %d)\n", eventMsg->new_dev.address);

    if (usb_host_device_open(clientHdl, eventMsg->new_dev.address, &devHdl) != ESP_OK) {
      Serial.println("[MIDI] Blad otwarcia urzadzenia USB");
      return;
    }

    const usb_device_desc_t* devDesc;
    if (usb_host_get_device_descriptor(devHdl, &devDesc) == ESP_OK) {
      Serial.printf("[MIDI] VID: 0x%04X, PID: 0x%04X\n", devDesc->idVendor, devDesc->idProduct);
    }

    const usb_config_desc_t* cfgDesc;
    if (usb_host_get_active_config_descriptor(devHdl, &cfgDesc) != ESP_OK) {
      Serial.println("[MIDI] Blad odczytu deskryptora konfiguracji");
      return;
    }

    const uint8_t* p = (const uint8_t*)cfgDesc;
    int offset = 0;

    uint8_t currentIfNum   = 0xFF;
    uint8_t currentIfClass = 0;
    uint8_t currentIfSub   = 0;

    uint8_t fallbackIfNum  = 0xFF;
    uint8_t fallbackEpAddr = 0;
    uint16_t fallbackMps   = 64;

    uint8_t chosenIfNum    = 0xFF;
    uint8_t chosenEpAddr   = 0;
    uint16_t chosenMps     = 64;

    while (offset < cfgDesc->wTotalLength) {
      uint8_t len  = p[offset];
      uint8_t type = p[offset + 1];
      if (len == 0) break;

      if (type == USB_B_DESCRIPTOR_TYPE_INTERFACE && len >= 9) {
        currentIfNum   = p[offset + 2];
        currentIfClass = p[offset + 5];
        currentIfSub   = p[offset + 6];
        Serial.printf("[MIDI] Interfejs #%d: Class=0x%02X, SubClass=0x%02X\n",
                      currentIfNum, currentIfClass, currentIfSub);
      } else if (type == USB_B_DESCRIPTOR_TYPE_ENDPOINT && len >= 7 && currentIfNum != 0xFF) {
        uint8_t epAddr  = p[offset + 2];
        uint8_t epAttr  = p[offset + 3] & 0x03; // 2 = Bulk, 3 = Interrupt
        uint16_t mps    = p[offset + 4] | (p[offset + 5] << 8);
        Serial.printf("[MIDI]   Endpoint 0x%02X (typ=%d, mps=%d)\n", epAddr, epAttr, mps);

        if ((epAddr & 0x80) && (epAttr == 2 || epAttr == 3)) {
          if (currentIfClass == 0x01 && currentIfSub == 0x03) {
            chosenIfNum  = currentIfNum;
            chosenEpAddr = epAddr;
            chosenMps    = mps;
          } else if (fallbackIfNum == 0xFF && (currentIfClass == 0xFF || currentIfClass == 0x01)) {
            fallbackIfNum  = currentIfNum;
            fallbackEpAddr = epAddr;
            fallbackMps    = mps;
          }
        }
      }
      offset += len;
    }

    if (chosenIfNum == 0xFF && fallbackIfNum != 0xFF) {
      chosenIfNum  = fallbackIfNum;
      chosenEpAddr = fallbackEpAddr;
      chosenMps    = fallbackMps;
      Serial.println("[MIDI] Uzywam interfejsu Vendor-Specific (Korg / Yamaha)");
    }

    if (chosenIfNum != 0xFF) {
      midiInEp = chosenEpAddr;
      esp_err_t err = usb_host_interface_claim(clientHdl, devHdl, chosenIfNum, 0);
      Serial.printf("[MIDI] Claim interfejsu #%d, EP 0x%02X -> wynik: %d\n",
                    chosenIfNum, midiInEp, err);

      if (err == ESP_OK && usb_host_transfer_alloc(chosenMps, 0, &inXfer) == ESP_OK) {
        inXfer->device_handle    = devHdl;
        inXfer->bEndpointAddress = midiInEp;
        inXfer->callback         = midiInCallback;
        inXfer->num_bytes        = chosenMps;
        deviceReady = true;
        if (gState) gState->midiConnected = true;
        usb_host_transfer_submit(inXfer);
        Serial.println("[MIDI] POLACZONO! Nasluch nut MIDI aktywny.");
      }
    } else {
      Serial.println("[MIDI] Nie znaleziono pasujacego endpointu IN!");
    }

  } else if (eventMsg->event == USB_HOST_CLIENT_EVENT_DEV_GONE) {
    Serial.println("[MIDI] Urzadzenie USB odlaczone.");
    deviceReady = false;
    if (gState) gState->midiConnected = false;
    if (inXfer) {
      usb_host_transfer_free(inXfer);
      inXfer = nullptr;
    }
    if (devHdl) {
      usb_host_device_close(clientHdl, devHdl);
      devHdl = nullptr;
    }
  }
}

void MidiHandler::begin(SystemState* state, LearningEngine* engine) {
  _state  = state;
  _engine = engine;
  gState  = state;
  gEngine = engine;

  usb_host_config_t hostCfg = {
    .skip_phy_setup = false,
    .intr_flags     = ESP_INTR_FLAG_LEVEL1
  };
  esp_err_t err = usb_host_install(&hostCfg);
  if (err != ESP_OK) {
    Serial.printf("[MIDI] Blad instalacji USB Host: %d\n", err);
    return;
  }
  Serial.println("[MIDI] USB Host zainstalowany pomyslnie.");

  usb_host_client_config_t clientCfg = {
    .is_synchronous    = false,
    .max_num_event_msg = 5,
    .async = {
      .client_event_callback = clientEventCallback,
      .callback_arg          = nullptr
    }
  };
  usb_host_client_register(&clientCfg, &clientHdl);
}

void MidiHandler::update() {
  uint32_t eventFlags = 0;
  usb_host_lib_handle_events(0, &eventFlags);
  if (clientHdl) {
    usb_host_client_handle_events(clientHdl, 0);
  }

  // Odbior komunikatow MIDI z PC po kablu USB COM (Serial)
  while (Serial.available() > 0) {
    uint8_t b = Serial.read();

    if (b & 0x80) {
      if (b >= 0xF8) continue;
      midiComBuf[0] = b;
      midiComIdx = 1;
    } else if (midiComIdx > 0 && midiComIdx < 3) {
      midiComBuf[midiComIdx++] = b;

      if (midiComIdx == 3) {
        midiComIdx = 0;
        if (!gEngine) continue;

        if (gState && !gState->midiConnected) {
          gState->midiConnected = true;
        }

        uint8_t status = midiComBuf[0] & 0xF0;
        uint8_t note   = midiComBuf[1] & 0x7F;
        uint8_t vel    = midiComBuf[2] & 0x7F;

        if (status == 0x90) {
          gEngine->onNoteOn(note, vel);
        } else if (status == 0x80) {
          gEngine->onNoteOff(note);
        }
      }
    }
  }
}
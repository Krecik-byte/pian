#pragma once
#include <Arduino.h>

// --- PINY SPRZETOWE (ESP32-S3-N16R8) ---
constexpr uint8_t PIN_I2C_SDA = 8;
constexpr uint8_t PIN_I2C_SCK = 9;

constexpr uint8_t PIN_BTN_UP   = 5;
constexpr uint8_t PIN_BTN_DOWN = 6;
constexpr uint8_t PIN_BTN_OK   = 7;
constexpr uint8_t PIN_BTN_BACK = 15;

constexpr uint8_t PIN_LED_DATA = 4;

// --- PARAMETRY TASMY LED (zgodnie z esp_controller.py) ---
constexpr uint16_t NUM_LEDS    = 144;
constexpr uint16_t ACTIVE_LEDS = 122;

// --- PARAMETRY EKRANU OLED SH1106 ---
constexpr uint8_t OLED_WIDTH   = 128;
constexpr uint8_t OLED_HEIGHT  = 64;
constexpr uint8_t OLED_ADDRESS = 0x3C;

// --- TRYBY NAUKI (zgodnie z game_engine.py) ---
enum GameMode : uint8_t {
  MODE_WAIT = 0, // Zatrzymuje czas utworu, az gracz nacisnie wlasciwa nute
  MODE_FLOW = 1, // Czas plynie ciagle, oceniana jest dokladnosc trafienia
  MODE_LIVE = 2  // Swobodna gra bez pliku MIDI: podswietla tylko wcisniete klawisze
};

// --- PROFIL WSKAZOWEK NA TASMIE LED ---
enum CuePreset : uint8_t {
  CUE_DEFAULT = 0, // Domyslny sposob dzialania urzadzenia
  CUE_SIMPLE  = 1  // Uproszczony: biezaca zielona, nastepna przygaszona zolta (bez dlugosci i hold)
};

// --- EFEKTY W TRYBIE LIVE ---
enum LiveEffectMode : uint8_t {
  LIVE_SOLID  = 0, // Swieci podczas trzymania, gasnie od razu po puszczeniu
  LIVE_FADE   = 1, // Wybrany kolor + wygaszanie przez zadany czas po puszczeniu
  LIVE_RIPPLE = 2  // Fala diod rozchodzaca sie wokol wcisnietego klawisza
};

// --- STANY TRZYMANEJ NUTY (zgodnie z learning_tool.py) ---
enum HoldState : uint8_t {
  HOLD_STATE_HOLD        = 0, // Trzymaj: stale swiatlo + puls w rytm uderzen
  HOLD_STATE_RELEASE_NOW = 1, // Nuta sie skonczyla: czerwony blysk "pusc!"
  HOLD_STATE_OVER_QUIET  = 2, // Po blysku: ciemno, czekamy na puszczenie
  HOLD_STATE_OVER_BLINK  = 3  // Trzymane za dlugo: czerwone miganie
};

// --- STRUKTURA POJEDYNCZEJ NUTY W PARTYTUZE ---
struct SongNote {
  uint8_t note;       // Numer nuty MIDI (0..127)
  float   startTime;  // Czas rozpoczecia [s]
  float   duration;  // Czas trwania [s]
  uint8_t durClass;   // Klasa dlugosci 0..3 (wyliczana automatycznie)
  uint8_t velocity;   // Sila uderzenia MIDI 1..127
  bool    hit;        // Czy zostala juz trafiona
};

// --- DANE EFEKTOW LIVE ---
struct LiveFadeVisual {
  bool     active    = false;
  uint32_t releaseMs = 0;
};

struct LiveRippleVisual {
  bool     active     = false;
  uint8_t  note       = 0;
  uint32_t startMs    = 0;
  uint32_t durationMs = 450; // Staly czas trwania fali [ms]
};

// --- DANE WIZUALNE DO RENDEROWANIA NA TASMIE LED ---
struct HeldNoteVisual {
  uint8_t note;
  uint8_t state;      // HoldState (0..3)
  uint8_t phasePct;   // Faza uderzenia 0..100%
};

struct RenderFrameData {
  bool    activeKeys[128]   = {false};
  bool    wrongKeys[128]    = {false};
  bool    earlyKeys[128]    = {false};
  bool    upcomingKeys[128] = {false};
  uint8_t upcomingCls[128]  = {0};
  uint8_t upcomingVel[128]  = {90};
  uint8_t upcomingFin[128]  = {1};

  int     hintNote          = -1;
  uint8_t hintCls           = 0;
  uint8_t hintVel           = 90;
  uint8_t hintFinger        = 1;

  int     nextNote          = -1; // Najblizsza nastepna nuta po biezacej grupie

  HeldNoteVisual heldNotes[16];
  uint8_t heldCount         = 0;

  LiveFadeVisual   liveFade[128];
  LiveRippleVisual liveRipples[8];
};

// --- WSPOLDZIELONY STAN SYSTEMU ---
struct SystemState {
  // Ustawienia i kalibracja
  uint8_t gameMode      = MODE_WAIT;
  uint8_t cuePreset     = CUE_DEFAULT;
  uint8_t ledBrightness = 50;   // Bezpieczna domyslna jasnosc przy zasilaniu z USB
  uint8_t midiStart     = 36;   // Domyslnie C2 (zmieniane przez kalibracje)
  uint8_t numKeys       = 61;   // Domyslnie 5 oktaw (zmieniane przez kalibracje)

  // Backlight (niezalezny od RGB; domyslnie bialy + lagodna jasnosc)
  bool     backlightEnabled = true;
  uint8_t  backlightR       = 255;
  uint8_t  backlightG       = 255;
  uint8_t  backlightB       = 255;
  uint8_t  backlightBri     = 25;

  // Ustawienia trybu LIVE
  uint8_t  liveEffect       = LIVE_SOLID;
  uint8_t  liveR            = 0;
  uint8_t  liveG            = 180;
  uint8_t  liveB            = 255;
  uint16_t liveFadeMs       = 600; // Czas fadeowania [ms] dla LIVE_FADE

  // Opcja RGB dla wcisnietych klawiszy (styl Razer + regulacja predkosci)
  bool     rgbEnabled       = false;
  uint8_t  rgbSpeed         = 8;     // Predkosc zmiany kolorow teczy (1..20)

  // Customizacja podpowiedzi LED dla nauczyciela (domyslnie jak w bazowym trybie)
  bool     fingerColorEnabled   = false;
  bool     durationColorEnabled = false;
  bool     accentCueEnabled     = false;
  bool     holdCueEnabled       = true;

  // Kolory dla palcow 1..5 (R, G, B)
  uint8_t  fingerR[5] = {255, 50,  180, 255, 255};
  uint8_t  fingerG[5] = {180, 180, 50,  140, 60};
  uint8_t  fingerB[5] = {40,  255, 255, 40,  160};

  // Kolory dla klas dlugosci nut 0..3 (R, G, B)
  uint8_t  durR[4] = {150, 255, 255, 200};
  uint8_t  durG[4] = {0,   0,   190, 200};
  uint8_t  durB[4] = {255, 130, 0,   200};

  // Stan kalibracji (0 = brak, 1 = czekam na lewy klawisz, 2 = czekam na prawy)
  uint8_t calibStep     = 0;
  uint8_t calibTempMin  = 36;

  // Stan rozgrywki i MIDI
  bool    midiConnected = false;
  int32_t score         = 0;
  bool    isWaiting     = false;
  bool    songFinished  = false;
  char    feedbackText[18] = "GOTOWY";
  char    handHint[16]     = "";
  unsigned long feedbackExpireMs = 0;

  // Zestaw danych dla LedController
  RenderFrameData frame;
};
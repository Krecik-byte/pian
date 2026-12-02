#include "web_portal.h"
#include <pgmspace.h>

static const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="pl">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>Piano Hero - Konfiguracja i MIDI</title>
<style>
  :root { --bg: #0f172a; --card: #1e293b; --accent: #38bdf8; --green: #22c55e; --text: #f8fafc; }
  * { box-sizing: border-box; font-family: system-ui, -apple-system, sans-serif; }
  body { margin: 0 auto; padding: 16px; background: var(--bg); color: var(--text); max-width: 540px; }
  h1 { font-size: 1.25rem; margin: 0 0 14px; display: flex; justify-content: space-between; align-items: center; }
  .badge { font-size: 0.75rem; background: #0284c7; padding: 4px 10px; border-radius: 99px; }
  .card { background: var(--card); border-radius: 12px; padding: 16px; margin-bottom: 14px; box-shadow: 0 4px 12px rgba(0,0,0,0.3); }
  .card-title { font-weight: 700; font-size: 0.95rem; margin-bottom: 10px; color: #e2e8f0; }
  .stats { display: grid; grid-template-columns: repeat(3, 1fr); gap: 8px; text-align: center; }
  .stat-val { font-size: 1.3rem; font-weight: 700; color: var(--accent); }
  .stat-lbl { font-size: 0.72rem; color: #94a3b8; margin-top: 2px; }
  .row { display: flex; gap: 8px; flex-wrap: wrap; align-items: center; }
  .finger-grid { display: grid; grid-template-columns: repeat(5, 1fr); gap: 8px; margin-top: 8px; text-align: center; }
  .dur-grid { display: grid; grid-template-columns: repeat(4, 1fr); gap: 8px; margin-top: 8px; text-align: center; }
  .finger-box { background: #0f172a; border-radius: 8px; padding: 8px 4px; }
  .finger-box span { display: block; font-size: 0.72rem; color: #cbd5e1; margin-bottom: 4px; font-weight: 600; }
  button { background: #334155; color: white; border: none; padding: 10px 12px; border-radius: 8px; font-weight: 600; cursor: pointer; flex: 1; font-size: 0.82rem; }
  button.active { background: var(--green); color: #052e16; }
  button.primary { background: var(--accent); color: #0f172a; }
  button:active { transform: scale(0.98); }
  label { display: block; font-size: 0.82rem; color: #cbd5e1; margin-top: 12px; margin-bottom: 4px; }
  input[type=range] { width: 100%; accent-color: var(--accent); }
  input[type=number] { width: 100%; padding: 8px 10px; border-radius: 8px; border: 1px solid #334155; background: #0f172a; color: white; font-size: 0.9rem; }
  input[type=color] { width: 44px; height: 34px; border: none; background: transparent; cursor: pointer; padding: 0; }
  input[type=file] { width: 100%; padding: 10px; background: #0f172a; border: 1px dashed #475569; border-radius: 8px; color: #cbd5e1; }
  #log { font-size: 0.8rem; color: #94a3b8; margin-top: 8px; }
</style>
</head>
<body>
  <h1>Piano Hero ESP32 <span class="badge">Wi-Fi AP</span></h1>

  <div class="card stats">
    <div><div class="stat-val" id="scoreVal">0</div><div class="stat-lbl">WYNIK</div></div>
    <div><div class="stat-val" id="modeVal">WAIT</div><div class="stat-lbl">TRYB</div></div>
    <div><div class="stat-val" id="fbVal">GOTOWY</div><div class="stat-lbl">STATUS</div></div>
  </div>

  <div class="card">
    <div class="card-title">1. Wgraj plik utworu (.mid)</div>
    <input type="file" id="midiFile" accept=".mid,.midi" onchange="handleMidiUpload(this.files[0])">
    <div id="log">Wybierz plik MIDI (maks. 128 nut) do załadowania na ESP32.</div>
  </div>

  <div class="card">
    <div class="card-title">2. Tryb pracy, tempo i jasność główna</div>
    <div class="row">
      <button id="btnWait" onclick="sendCtrl('mode=0')">WAIT</button>
      <button id="btnFlow" onclick="sendCtrl('mode=1')">FLOW</button>
      <button id="btnLive" onclick="sendCtrl('mode=2')">LIVE</button>
      <button class="primary" onclick="sendCtrl('cmd=reset')">RESTART</button>
    </div>

    <label>Tempo utworu: <b id="bpmLbl">120</b> BPM</label>
    <input type="range" id="bpmSlider" min="50" max="200" step="5" value="120"
           oninput="bpmDragging=true; document.getElementById('bpmLbl').innerText=this.value"
           onchange="sendCtrl('bpm='+this.value); bpmDragging=false">

    <label>Jasność główna LED: <b id="briLbl">50</b></label>
    <input type="range" id="briSlider" min="5" max="200" value="50"
           oninput="document.getElementById('briLbl').innerText=this.value"
           onchange="sendCtrl('bri='+this.value)">
  </div>

  <div class="card">
    <div class="card-title">3. Backlight (stałe podświetlenie klawiszy)</div>
    <div class="row">
      <button id="btnBl" onclick="toggleBacklight()">BACKLIGHT: WŁ</button>
      <label style="margin:0;">Kolor (biały):</label>
      <input type="color" id="blColor" value="#ffffff" onchange="applyBacklightColor()">
    </div>
    <label>Jasność backlightu: <b id="blBriLbl">25</b></label>
    <input type="range" id="blBriSlider" min="0" max="120" value="25"
           oninput="document.getElementById('blBriLbl').innerText=this.value"
           onchange="sendCtrl('blbri='+this.value)">
  </div>

  <div class="card">
    <div class="card-title">4. Efekty i podświetlenie klawiszy (LIVE)</div>
    <div class="row">
      <button id="btnEffSolid" onclick="sendCtrl('liveeff=0')">SOLID</button>
      <button id="btnEffFade" onclick="sendCtrl('liveeff=1')">FADE</button>
      <button id="btnEffRipple" onclick="sendCtrl('liveeff=2')">RIPPLE</button>
      <input type="color" id="liveColor" value="#00b4ff" onchange="applyLiveColor()">
    </div>

    <div class="row" style="margin-top: 10px;">
      <button id="btnRgb" onclick="toggleRgb()">RGB KLAWISZY: WYŁ</button>
    </div>
    <label>Prędkość tęczy RGB: <b id="rgbSpdLbl">8</b></label>
    <input type="range" id="rgbSpdSlider" min="1" max="20" value="8"
           oninput="document.getElementById('rgbSpdLbl').innerText=this.value"
           onchange="sendCtrl('rgbspd='+this.value)">

    <label>Czas fadeowania (FADE): <b id="fadeLbl">600</b> ms</label>
    <input type="range" id="fadeSlider" min="150" max="2000" step="50" value="600"
           oninput="document.getElementById('fadeLbl').innerText=this.value"
           onchange="sendCtrl('fadem='+this.value)">
  </div>

  <div class="card">
    <div class="card-title">5. Wskazówki dydaktyczne LED (nauczyciel)</div>
    <div class="row">
      <button id="btnPresetDef" onclick="sendCtrl('preset=0')">PROFIL: DOMYŚLNY</button>
      <button id="btnPresetSim" onclick="sendCtrl('preset=1')">PROFIL: TYLKO TERAZ/NASTĘPNA</button>
    </div>

    <div class="row" style="margin-top: 8px;">
      <button id="btnFin" onclick="toggleFlag('fin')">PALCE (1-5): WYŁ</button>
      <button id="btnDur" onclick="toggleFlag('dur')">DŁUGOŚĆ NUT: WYŁ</button>
      <button id="btnVel" onclick="toggleFlag('vel')">DYNAMIKA VEL: WYŁ</button>
      <button id="btnHold" onclick="toggleFlag('hold')">CZAS TRZYMANIA: WŁ</button>
    </div>

    <label>Kolory palców 1–5 (1 = kciuk, 5 = mały):</label>
    <div class="finger-grid">
      <div class="finger-box"><span>P1</span><input type="color" id="finCol1" value="#ffb428" onchange="applyFingerColor(1)"></div>
      <div class="finger-box"><span>P2</span><input type="color" id="finCol2" value="#32b4ff" onchange="applyFingerColor(2)"></div>
      <div class="finger-box"><span>P3</span><input type="color" id="finCol3" value="#b432ff" onchange="applyFingerColor(3)"></div>
      <div class="finger-box"><span>P4</span><input type="color" id="finCol4" value="#ff8c28" onchange="applyFingerColor(4)"></div>
      <div class="finger-box"><span>P5</span><input type="color" id="finCol5" value="#ff3ca0" onchange="applyFingerColor(5)"></div>
    </div>

    <label>Kolory długości nut (0 = krótka, 1 = ćwierć, 2 = pół, 3 = długa):</label>
    <div class="dur-grid">
      <div class="finger-box"><span>D0</span><input type="color" id="durCol0" value="#9600ff" onchange="applyDurColor(0)"></div>
      <div class="finger-box"><span>D1</span><input type="color" id="durCol1" value="#ff0082" onchange="applyDurColor(1)"></div>
      <div class="finger-box"><span>D2</span><input type="color" id="durCol2" value="#ffbe00" onchange="applyDurColor(2)"></div>
      <div class="finger-box"><span>D3</span><input type="color" id="durCol3" value="#c8c8c8" onchange="applyDurColor(3)"></div>
    </div>
  </div>

  <div class="card">
    <div class="card-title">6. Zakres klawiatury</div>
    <div class="row">
      <div style="flex:1;">
        <label style="margin-top:0;">Pierwsza nuta MIDI (C2=36)</label>
        <input type="number" id="midiStart" min="0" max="108" value="36">
      </div>
      <div style="flex:1;">
        <label style="margin-top:0;">Liczba klawiszy (np. 61)</label>
        <input type="number" id="numKeys" min="12" max="88" value="61">
      </div>
    </div>
    <div class="row" style="margin-top: 10px;">
      <button onclick="applyKeys()">ZAPISZ ZAKRES KLAWIATURY</button>
      <button onclick="sendCtrl('cmd=calib')">KALIBRACJA Z KLAWIATURY</button>
    </div>
  </div>

<script>
let curRgb = false, curBl = true, bpmDragging = false, colorEditing = false;
let flags = { fin: false, dur: false, vel: false, hold: true };

function sendCtrl(query) {
  fetch('/api/ctrl?' + query).then(pollState);
}

function toggleRgb() {
  sendCtrl('rgb=' + (curRgb ? 0 : 1));
}

function toggleBacklight() {
  sendCtrl('bl=' + (curBl ? 0 : 1));
}

function toggleFlag(key) {
  sendCtrl(key + '=' + (flags[key] ? 0 : 1));
}

function hexToRgb(hex) {
  const n = parseInt(hex.slice(1), 16);
  return { r: (n >> 16) & 255, g: (n >> 8) & 255, b: n & 255 };
}

function rgbToHex(r, g, b) {
  const toH = v => Math.max(0, Math.min(255, v | 0)).toString(16).padStart(2, '0');
  return '#' + toH(r) + toH(g) + toH(b);
}

function applyBacklightColor() {
  const c = hexToRgb(document.getElementById('blColor').value);
  sendCtrl(`blr=${c.r}&blg=${c.g}&blb=${c.b}`);
}

function applyLiveColor() {
  const c = hexToRgb(document.getElementById('liveColor').value);
  sendCtrl(`liver=${c.r}&liveg=${c.g}&liveb=${c.b}`);
}

function applyFingerColor(idx) {
  colorEditing = true;
  const c = hexToRgb(document.getElementById('finCol' + idx).value);
  fetch(`/api/ctrl?f${idx}r=${c.r}&f${idx}g=${c.g}&f${idx}b=${c.b}`)
    .finally(() => { setTimeout(() => { colorEditing = false; pollState(); }, 400); });
}

function applyDurColor(idx) {
  colorEditing = true;
  const c = hexToRgb(document.getElementById('durCol' + idx).value);
  fetch(`/api/ctrl?d${idx}r=${c.r}&d${idx}g=${c.g}&d${idx}b=${c.b}`)
    .finally(() => { setTimeout(() => { colorEditing = false; pollState(); }, 400); });
}

function applyKeys() {
  const s = document.getElementById('midiStart').value;
  const k = document.getElementById('numKeys').value;
  sendCtrl(`start=${s}&keys=${k}`);
}

function pollState() {
  fetch('/api/state').then(r => r.json()).then(d => {
    const modes = ['WAIT', 'FLOW', 'LIVE'];
    const preset = d.preset || 0;
    curRgb = !!d.rgb;
    curBl  = !!d.bl;
    flags.fin  = !!d.fin;
    flags.dur  = !!d.dur;
    flags.vel  = !!d.vel;
    flags.hold = (d.hold === undefined) ? true : !!d.hold;

    document.getElementById('scoreVal').innerText = d.mode === 2 ? '—' : d.score;
    document.getElementById('modeVal').innerText = modes[d.mode] || 'WAIT';
    document.getElementById('fbVal').innerText = d.fb;
    document.getElementById('btnWait').className = d.mode === 0 ? 'active' : '';
    document.getElementById('btnFlow').className = d.mode === 1 ? 'active' : '';
    document.getElementById('btnLive').className = d.mode === 2 ? 'active' : '';
    document.getElementById('btnPresetDef').className = preset === 0 ? 'active' : '';
    document.getElementById('btnPresetSim').className = preset === 1 ? 'active' : '';
    document.getElementById('btnRgb').className = curRgb ? 'active' : '';
    document.getElementById('btnRgb').innerText = 'RGB KLAWISZY: ' + (curRgb ? 'WŁ' : 'WYŁ');
    document.getElementById('btnBl').className = curBl ? 'active' : '';
    document.getElementById('btnBl').innerText = 'BACKLIGHT: ' + (curBl ? 'WŁ' : 'WYŁ');
    document.getElementById('btnEffSolid').className = d.liveeff === 0 ? 'active' : '';
    document.getElementById('btnEffFade').className = d.liveeff === 1 ? 'active' : '';
    document.getElementById('btnEffRipple').className = d.liveeff === 2 ? 'active' : '';

    document.getElementById('btnFin').className = flags.fin ? 'active' : '';
    document.getElementById('btnFin').innerText = 'PALCE (1-5): ' + (flags.fin ? 'WŁ' : 'WYŁ');
    document.getElementById('btnDur').className = flags.dur ? 'active' : '';
    document.getElementById('btnDur').innerText = 'DŁUGOŚĆ NUT: ' + (flags.dur ? 'WŁ' : 'WYŁ');
    document.getElementById('btnVel').className = flags.vel ? 'active' : '';
    document.getElementById('btnVel').innerText = 'DYNAMIKA VEL: ' + (flags.vel ? 'WŁ' : 'WYŁ');
    document.getElementById('btnHold').className = flags.hold ? 'active' : '';
    document.getElementById('btnHold').innerText = 'CZAS TRZYMANIA: ' + (flags.hold ? 'WŁ' : 'WYŁ');

    if (!colorEditing && Array.isArray(d.fcols) && d.fcols.length === 5) {
      for (let i = 0; i < 5; i++) {
        const rgb = d.fcols[i];
        if (Array.isArray(rgb) && rgb.length === 3) {
          document.getElementById('finCol' + (i + 1)).value = rgbToHex(rgb[0], rgb[1], rgb[2]);
        }
      }
    }

    if (!colorEditing && Array.isArray(d.dcols) && d.dcols.length === 4) {
      for (let i = 0; i < 4; i++) {
        const rgb = d.dcols[i];
        if (Array.isArray(rgb) && rgb.length === 3) {
          document.getElementById('durCol' + i).value = rgbToHex(rgb[0], rgb[1], rgb[2]);
        }
      }
    }

    if (!bpmDragging && typeof d.bpm === 'number') {
      document.getElementById('bpmSlider').value = d.bpm;
      document.getElementById('bpmLbl').innerText = d.bpm;
    }
  }).catch(()=>{});
}
setInterval(pollState, 800);
pollState();

async function handleMidiUpload(file) {
  if (!file) return;
  const log = document.getElementById('log');
  log.innerText = 'Parsowanie pliku MIDI...';
  const buf = new Uint8Array(await file.arrayBuffer());
  let p = 0;
  const u32 = () => (buf[p++]<<24 | buf[p++]<<16 | buf[p++]<<8 | buf[p++]) >>> 0;
  const u16 = () => (buf[p++]<<8 | buf[p++]);
  if (u32() !== 0x4D546864) { log.innerText = 'Błąd: nieprawidłowy nagłówek MThd'; return; }
  const hdrLen = u32();
  u16();
  const nTrk = u16(), division = u16();
  p = 8 + hdrLen;

  let tempoUs = 500000;
  let rawNotes = [];

  for (let t = 0; t < nTrk && p < buf.length; t++) {
    if (u32() !== 0x4D54726B) break;
    const trkLen = u32();
    const trkEnd = p + trkLen;
    let tick = 0, runStatus = 0;
    let active = {};

    while (p < trkEnd) {
      let delta = 0, b = 0;
      do { b = buf[p++]; delta = (delta << 7) | (b & 0x7F); } while (b & 0x80);
      tick += delta;

      let status = buf[p];
      if (status & 0x80) { runStatus = status; p++; } else { status = runStatus; }

      if (status === 0xFF) {
        const metaType = buf[p++];
        let mLen = 0;
        do { b = buf[p++]; mLen = (mLen << 7) | (b & 0x7F); } while (b & 0x80);
        if (metaType === 0x51 && mLen === 3) {
          tempoUs = (buf[p]<<16) | (buf[p+1]<<8) | buf[p+2];
        }
        p += mLen;
      } else if (status === 0xF0 || status === 0xF7) {
        let sLen = 0;
        do { b = buf[p++]; sLen = (sLen << 7) | (b & 0x7F); } while (b & 0x80);
        p += sLen;
      } else {
        const type = status & 0xF0;
        const d1 = buf[p++];
        const d2 = (type === 0xC0 || type === 0xD0) ? 0 : buf[p++];
        const sec = (tick / division) * (tempoUs / 1000000.0);

        if (type === 0x90 && d2 > 0) {
          active[d1] = { sec: sec, vel: d2 };
        } else if (type === 0x80 || (type === 0x90 && d2 === 0)) {
          if (active[d1] !== undefined) {
            const dur = Math.max(0.12, sec - active[d1].sec);
            rawNotes.push({ n: d1, s: active[d1].sec, d: dur, v: active[d1].vel });
            delete active[d1];
          }
        }
      }
    }
    p = trkEnd;
  }

  rawNotes.sort((a, b) => a.s - b.s);
  const sliced = rawNotes.slice(0, 128);
  if (sliced.length === 0) { log.innerText = 'Brak nut w pliku MIDI.'; return; }

  const offset = sliced[0].s;
  const beatDur = (tempoUs / 1000000.0).toFixed(3);
  const payload = beatDur + ';' + sliced.map(x => `${x.n},${(x.s - offset).toFixed(3)},${x.d.toFixed(3)},${x.v}`).join('|');

  const res = await fetch('/api/song', { method: 'POST', body: payload });
  if (res.ok) log.innerText = `Załadowano ${sliced.length} nut z "${file.name}".`;
  else log.innerText = 'Błąd zapisu utworu na ESP32.';
}
</script>
</body>
</html>
)rawliteral";

void WebPortal::begin(SystemState* state, LearningEngine* engine) {
  _state  = state;
  _engine = engine;

  WiFi.mode(WIFI_AP);
  WiFi.softAP("PianoHero_AP", "12345678");

  Serial.print("[WEB] AP uruchomiony: PianoHero_AP (haslo: 12345678), IP: ");
  Serial.println(WiFi.softAPIP());

  _server.on("/", HTTP_GET, [this]() { handleRoot(); });
  _server.on("/api/state", HTTP_GET, [this]() { handleState(); });
  _server.on("/api/ctrl", HTTP_GET, [this]() { handleControl(); });
  _server.on("/api/song", HTTP_POST, [this]() { handleUploadSong(); });

  _server.begin();
}

void WebPortal::update() {
  _server.handleClient();
}

void WebPortal::handleRoot() {
  _server.send_P(200, "text/html", INDEX_HTML);
}

void WebPortal::handleState() {
  if (!_state) return;
  uint16_t bpm = _engine ? _engine->getBpm() : 120;
  char buf[540];
  snprintf(buf, sizeof(buf),
           "{\"score\":%ld,\"mode\":%u,\"preset\":%u,\"fb\":\"%s\",\"rgb\":%u,\"bl\":%u,\"liveeff\":%u,\"bpm\":%u,\"fin\":%u,\"dur\":%u,\"vel\":%u,\"hold\":%u,\"fcols\":[[%u,%u,%u],[%u,%u,%u],[%u,%u,%u],[%u,%u,%u],[%u,%u,%u]],\"dcols\":[[%u,%u,%u],[%u,%u,%u],[%u,%u,%u],[%u,%u,%u]]}",
           (long)_state->score,
           _state->gameMode,
           _state->cuePreset,
           _state->feedbackText,
           _state->rgbEnabled ? 1 : 0,
           _state->backlightEnabled ? 1 : 0,
           _state->liveEffect,
           (unsigned)bpm,
           _state->fingerColorEnabled ? 1 : 0,
           _state->durationColorEnabled ? 1 : 0,
           _state->accentCueEnabled ? 1 : 0,
           _state->holdCueEnabled ? 1 : 0,
           _state->fingerR[0], _state->fingerG[0], _state->fingerB[0],
           _state->fingerR[1], _state->fingerG[1], _state->fingerB[1],
           _state->fingerR[2], _state->fingerG[2], _state->fingerB[2],
           _state->fingerR[3], _state->fingerG[3], _state->fingerB[3],
           _state->fingerR[4], _state->fingerG[4], _state->fingerB[4],
           _state->durR[0], _state->durG[0], _state->durB[0],
           _state->durR[1], _state->durG[1], _state->durB[1],
           _state->durR[2], _state->durG[2], _state->durB[2],
           _state->durR[3], _state->durG[3], _state->durB[3]);
  _server.send(200, "application/json", buf);
}

void WebPortal::handleControl() {
  if (!_state || !_engine) return;

  if (_server.hasArg("mode")) {
    uint8_t newMode = (uint8_t)constrain(_server.arg("mode").toInt(), 0, 2);
    _state->gameMode = newMode;
    if (newMode != MODE_LIVE) {
      _engine->resetSong();
    }
  }
  if (_server.hasArg("preset")) {
    _state->cuePreset = (uint8_t)constrain(_server.arg("preset").toInt(), 0, 1);
  }
  if (_server.hasArg("bpm")) {
    uint16_t bpm = (uint16_t)constrain(_server.arg("bpm").toInt(), 50, 200);
    _engine->setBpm(bpm);
  }
  if (_server.hasArg("bri")) {
    _state->ledBrightness = (uint8_t)constrain(_server.arg("bri").toInt(), 5, 255);
  }
  if (_server.hasArg("rgb")) {
    _state->rgbEnabled = (_server.arg("rgb").toInt() != 0);
  }
  if (_server.hasArg("rgbspd")) {
    _state->rgbSpeed = (uint8_t)constrain(_server.arg("rgbspd").toInt(), 1, 20);
  }
  if (_server.hasArg("bl")) {
    _state->backlightEnabled = (_server.arg("bl").toInt() != 0);
  }
  if (_server.hasArg("blbri")) {
    _state->backlightBri = (uint8_t)constrain(_server.arg("blbri").toInt(), 0, 255);
  }
  if (_server.hasArg("blr")) {
    _state->backlightR = (uint8_t)constrain(_server.arg("blr").toInt(), 0, 255);
  }
  if (_server.hasArg("blg")) {
    _state->backlightG = (uint8_t)constrain(_server.arg("blg").toInt(), 0, 255);
  }
  if (_server.hasArg("blb")) {
    _state->backlightB = (uint8_t)constrain(_server.arg("blb").toInt(), 0, 255);
  }
  if (_server.hasArg("liveeff")) {
    _state->liveEffect = (uint8_t)constrain(_server.arg("liveeff").toInt(), 0, 2);
  }
  if (_server.hasArg("liver")) {
    _state->liveR = (uint8_t)constrain(_server.arg("liver").toInt(), 0, 255);
  }
  if (_server.hasArg("liveg")) {
    _state->liveG = (uint8_t)constrain(_server.arg("liveg").toInt(), 0, 255);
  }
  if (_server.hasArg("liveb")) {
    _state->liveB = (uint8_t)constrain(_server.arg("liveb").toInt(), 0, 255);
  }
  if (_server.hasArg("fadem")) {
    _state->liveFadeMs = (uint16_t)constrain(_server.arg("fadem").toInt(), 150, 2000);
  }
  if (_server.hasArg("fin")) {
    _state->fingerColorEnabled = (_server.arg("fin").toInt() != 0);
  }
  if (_server.hasArg("dur")) {
    _state->durationColorEnabled = (_server.arg("dur").toInt() != 0);
  }
  if (_server.hasArg("vel")) {
    _state->accentCueEnabled = (_server.arg("vel").toInt() != 0);
  }
  if (_server.hasArg("hold")) {
    _state->holdCueEnabled = (_server.arg("hold").toInt() != 0);
  }
  for (uint8_t i = 0; i < 5; i++) {
    char kr[6], kg[6], kb[6];
    snprintf(kr, sizeof(kr), "f%ur", (unsigned)(i + 1));
    snprintf(kg, sizeof(kg), "f%ug", (unsigned)(i + 1));
    snprintf(kb, sizeof(kb), "f%ub", (unsigned)(i + 1));
    if (_server.hasArg(kr)) _state->fingerR[i] = (uint8_t)constrain(_server.arg(kr).toInt(), 0, 255);
    if (_server.hasArg(kg)) _state->fingerG[i] = (uint8_t)constrain(_server.arg(kg).toInt(), 0, 255);
    if (_server.hasArg(kb)) _state->fingerB[i] = (uint8_t)constrain(_server.arg(kb).toInt(), 0, 255);
  }
  for (uint8_t i = 0; i < 4; i++) {
    char kr[6], kg[6], kb[6];
    snprintf(kr, sizeof(kr), "d%ur", (unsigned)i);
    snprintf(kg, sizeof(kg), "d%ug", (unsigned)i);
    snprintf(kb, sizeof(kb), "d%ub", (unsigned)i);
    if (_server.hasArg(kr)) _state->durR[i] = (uint8_t)constrain(_server.arg(kr).toInt(), 0, 255);
    if (_server.hasArg(kg)) _state->durG[i] = (uint8_t)constrain(_server.arg(kg).toInt(), 0, 255);
    if (_server.hasArg(kb)) _state->durB[i] = (uint8_t)constrain(_server.arg(kb).toInt(), 0, 255);
  }
  if (_server.hasArg("start")) {
    _state->midiStart = (uint8_t)constrain(_server.arg("start").toInt(), 0, 127);
  }
  if (_server.hasArg("keys")) {
    _state->numKeys = (uint8_t)constrain(_server.arg("keys").toInt(), 1, 128);
  }
  if (_server.hasArg("cmd")) {
    String cmd = _server.arg("cmd");
    if (cmd == "reset") _engine->resetSong();
    else if (cmd == "calib") _engine->startCalibration();
  }
  _server.send(200, "text/plain", "OK");
}

void WebPortal::handleUploadSong() {
  if (!_engine || !_server.hasArg("plain")) {
    _server.send(400, "text/plain", "Empty body");
    return;
  }

  String body = _server.arg("plain");
  int semiIdx = body.indexOf(';');
  if (semiIdx < 0) {
    _server.send(400, "text/plain", "Invalid format");
    return;
  }

  float beatDuration = body.substring(0, semiIdx).toFloat();
  String list = body.substring(semiIdx + 1);

  SongNote parsed[128];
  uint16_t count = 0;

  int pos = 0;
  while (pos < (int)list.length() && count < 128) {
    int nextBar = list.indexOf('|', pos);
    String token = (nextBar == -1) ? list.substring(pos) : list.substring(pos, nextBar);

    int c1 = token.indexOf(',');
    int c2 = token.indexOf(',', c1 + 1);
    int c3 = (c2 > c1) ? token.indexOf(',', c2 + 1) : -1;
    if (c1 > 0 && c2 > c1) {
      parsed[count].note      = (uint8_t)token.substring(0, c1).toInt();
      parsed[count].startTime = token.substring(c1 + 1, c2).toFloat();
      if (c3 > c2) {
        parsed[count].duration = token.substring(c2 + 1, c3).toFloat();
        int rawVel = token.substring(c3 + 1).toInt();
        parsed[count].velocity = (uint8_t)constrain(rawVel, 1, 127);
      } else {
        parsed[count].duration = token.substring(c2 + 1).toFloat();
        parsed[count].velocity = 90;
      }
      parsed[count].durClass  = 0;
      parsed[count].hit       = false;
      count++;
    }

    if (nextBar == -1) break;
    pos = nextBar + 1;
  }

  if (_engine->loadCustomSong(parsed, count, beatDuration)) {
    Serial.printf("[WEB] Zaladowano nowy utwor (%u nut)\n", count);
    _server.send(200, "text/plain", "OK");
  } else {
    _server.send(400, "text/plain", "Failed");
  }
}
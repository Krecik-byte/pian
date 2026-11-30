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
  button { background: #334155; color: white; border: none; padding: 10px 12px; border-radius: 8px; font-weight: 600; cursor: pointer; flex: 1; font-size: 0.82rem; }
  button.active { background: var(--green); color: #052e16; }
  button.primary { background: var(--accent); color: #0f172a; }
  button:active { transform: scale(0.98); }
  label { display: block; font-size: 0.82rem; color: #cbd5e1; margin-top: 12px; margin-bottom: 4px; }
  input[type=range] { width: 100%; accent-color: var(--accent); }
  input[type=number] { width: 100%; padding: 8px 10px; border-radius: 8px; border: 1px solid #334155; background: #0f172a; color: white; font-size: 0.9rem; }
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
    <div class="card-title">2. Ustawienia rozgrywki i taśmy LED</div>
    <div class="row">
      <button id="btnWait" onclick="sendCtrl('mode=0')">TRYB WAIT</button>
      <button id="btnFlow" onclick="sendCtrl('mode=1')">TRYB FLOW</button>
      <button id="btnLive" onclick="sendCtrl('mode=2')">TRYB LIVE</button>
      <button class="primary" onclick="sendCtrl('cmd=reset')">RESTART</button>
    </div>

    <label>Jasność LED: <b id="briLbl">50</b></label>
    <input type="range" id="briSlider" min="5" max="200" value="50"
           oninput="document.getElementById('briLbl').innerText=this.value"
           onchange="sendCtrl('bri='+this.value)">

    <div class="row" style="margin-top: 10px;">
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
function sendCtrl(query) {
  fetch('/api/ctrl?' + query).then(pollState);
}

function applyKeys() {
  const s = document.getElementById('midiStart').value;
  const k = document.getElementById('numKeys').value;
  sendCtrl(`start=${s}&keys=${k}`);
}

function pollState() {
  fetch('/api/state').then(r => r.json()).then(d => {
    const modes = ['WAIT', 'FLOW', 'LIVE'];
    document.getElementById('scoreVal').innerText = d.mode === 2 ? '—' : d.score;
    document.getElementById('modeVal').innerText = modes[d.mode] || 'WAIT';
    document.getElementById('fbVal').innerText = d.fb;
    document.getElementById('btnWait').className = d.mode === 0 ? 'active' : '';
    document.getElementById('btnFlow').className = d.mode === 1 ? 'active' : '';
    document.getElementById('btnLive').className = d.mode === 2 ? 'active' : '';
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
          active[d1] = sec;
        } else if (type === 0x80 || (type === 0x90 && d2 === 0)) {
          if (active[d1] !== undefined) {
            const dur = Math.max(0.12, sec - active[d1]);
            rawNotes.push({ n: d1, s: active[d1], d: dur });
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
  const payload = beatDur + ';' + sliced.map(x => `${x.n},${(x.s - offset).toFixed(3)},${x.d.toFixed(3)}`).join('|');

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
  char buf[128];
  snprintf(buf, sizeof(buf), "{\"score\":%ld,\"mode\":%u,\"fb\":\"%s\"}",
           (long)_state->score, _state->gameMode, _state->feedbackText);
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
  if (_server.hasArg("bri")) {
    _state->ledBrightness = (uint8_t)constrain(_server.arg("bri").toInt(), 5, 255);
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
    if (c1 > 0 && c2 > c1) {
      parsed[count].note      = (uint8_t)token.substring(0, c1).toInt();
      parsed[count].startTime = token.substring(c1 + 1, c2).toFloat();
      parsed[count].duration  = token.substring(c2 + 1).toFloat();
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
#ifndef WEB_H
#define WEB_H

#include <Arduino.h>

const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>EV DC Energy Logger</title>
  <style>
    body { font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif; background: #121212; color: #E0E0E0; text-align: center; margin: 0; padding: 10px; }
    h2 { color: #00E676; margin: 10px 0; font-size: 1.4rem; }
    .grid { display: grid; grid-template-columns: repeat(2, 1fr); gap: 10px; max-width: 500px; margin: 0 auto; }
    .card { background: #1E1E1E; padding: 12px; border-radius: 8px; border: 1px solid #333; text-align: left; }
    .card-title { font-size: 0.75rem; color: #9E9E9E; text-transform: uppercase; letter-spacing: 0.5px; }
    .val { font-size: 1.3rem; font-weight: bold; margin-top: 4px; color: #4FC3F7; }
    .unit { font-size: 0.75rem; color: #757575; }
    .full-width { grid-column: span 2; text-align: center; }
    .controls { max-width: 500px; margin: 15px auto; background: #1E1E1E; padding: 14px; border-radius: 8px; border: 1px solid #333; text-align: left; }
    .field { margin-bottom: 10px; }
    .field label { display: block; font-size: 0.82rem; font-weight: 600; color: #D0D0D0; margin-bottom: 2px; }
    .hint { font-size: 0.74rem; color: #8A8A8A; margin-bottom: 4px; }
    input, select, button { width: 100%; padding: 10px; margin: 4px 0; border-radius: 6px; border: 1px solid #444; background: #2C2C2C; color: #FFF; font-size: 0.92rem; box-sizing: border-box; }
    button { background: #00E676; color: #000; font-weight: bold; cursor: pointer; border: none; margin-top: 6px; }
    button.pause { background: #FF9800; }
    button:active { opacity: 0.8; }
    .file-list { max-width: 500px; margin: 15px auto; background: #1E1E1E; padding: 12px; border-radius: 8px; border: 1px solid #333; text-align: left; }
    a.file-link { color: #80D8FF; text-decoration: none; display: block; padding: 6px 0; border-bottom: 1px solid #2C2C2C; }
  </style>
</head>

<body>
  <h2>EV DC Energy Logger</h2>
  
  <div class="grid">
    <div class="card">
      <div class="card-title">Voltage</div>
      <div class="val"><span id="v">0.00</span> <span class="unit">V</span></div>
    </div>
    <div class="card">
      <div class="card-title">Current</div>
      <div class="val"><span id="i">0.00</span> <span class="unit">A</span></div>
    </div>
    <div class="card">
      <div class="card-title">Power</div>
      <div class="val"><span id="p">0.00</span> <span class="unit">W</span></div>
    </div>
    <div class="card">
      <div class="card-title">State of Charge</div>
      <div class="val"><span id="soc">0.0</span> <span class="unit">%</span></div>
    </div>
    <div class="card">
      <div class="card-title">Consumed Ah</div>
      <div class="val"><span id="dah">0.000</span> <span class="unit">Ah</span></div>
    </div>
    <div class="card">
      <div class="card-title">Consumed Energy</div>
      <div class="val"><span id="dwh">0.00</span> <span class="unit">Wh</span></div>
    </div>
    <div class="card full-width">
      <div class="card-title">Status / Log Interval</div>
      <div class="val" id="status" style="font-size: 1rem; color: #BDBDBD;">Initializing...</div>
    </div>
  </div>

  <div class="controls">
    <button id="pauseBtn" onclick="togglePause()">Pause Logging</button>
    <button onclick="resetSoc()">Reset SoC (100%)</button>
    <hr style="border:0; border-top:1px solid #333; margin:10px 0;">
    <div class="card-title" style="margin-bottom:10px;">Pack Configuration</div>

    <div class="field">
      <label for="cfgChem">Battery Chemistry</label>
      <select id="cfgChem">
        <option value="0">LFP (3.2 V/cell)</option>
        <option value="1">NMC (3.6 V/cell)</option>
        <option value="2">Lead Acid (12 V blocks)</option>
      </select>
    </div>

    <div class="field">
      <label for="cfgSeries">Series Count</label>
      <div class="hint">Cells in series (Lead Acid: number of 12 V blocks)</div>
      <input type="number" id="cfgSeries" step="1" min="1" max="30" placeholder="e.g. 4">
    </div>

    <div class="field">
      <label for="cfgAh">Pack Capacity (Ah)</label>
      <input type="number" id="cfgAh" step="0.1" min="0.1" placeholder="e.g. 15.0">
    </div>

    <div class="field">
      <label for="cfgCut">Cell Cutoff Voltage (V, optional)</label>
      <div class="hint">Pack cutoff = this value &times; cell count. Leave 0 for chemistry default.</div>
      <input type="number" id="cfgCut" step="0.01" min="0" max="4.0" placeholder="0 = default">
      <div id="cutInfo" style="font-size:0.78rem;color:#00E676;margin-top:2px;"></div>
    </div>

    <div class="field">
      <label for="cfgOc">Overcurrent Limit (A)</label>
      <div class="hint">Triggers alarm after 10 s continuously above this value (1&ndash;90 A)</div>
      <input type="number" id="cfgOc" step="1" min="1" max="90" placeholder="e.g. 60">
    </div>

    <button onclick="saveConfig()">Save Settings to NVS</button>
  </div>

  <div class="file-list">
    <div class="card-title" style="margin-bottom:6px;">Recorded CSV Logs</div>
    <div id="files"><span style="color:#757575;">Loading file list...</span></div>
  </div>

  <script>
    let isPaused = false;

        function updateTelemetry() {
      fetch('/telemetry').then(r => r.json()).then(d => {
        document.getElementById('v').innerText = d.v.toFixed(2);
        document.getElementById('i').innerText = d.i.toFixed(2);
        document.getElementById('p').innerText = d.p.toFixed(2);
        document.getElementById('soc').innerText = d.soc.toFixed(1);
        document.getElementById('dah').innerText = d.dah.toFixed(3);
        document.getElementById('dwh').innerText = d.dwh.toFixed(2);

        const statusEl = document.getElementById('status');
        let alarms = [];
        if (d.uv) alarms.push("UNDERVOLTAGE");
        if (d.oc) alarms.push("OVERCURRENT");
        if (alarms.length) {
          statusEl.innerText = "ALARM: " + alarms.join(" + ");
          statusEl.style.color = "#FF5252";
        } else {
          statusEl.innerText = d.paused ? "PAUSED" : (d.rate === 1 ? "Active Logging (1 Hz)" : "Idle Logging (0.1 Hz)");
          statusEl.style.color = "#BDBDBD";
        }
      }).catch(err => console.log(err));
    }

    function loadFileList() {
      fetch('/files')
        .then(r => r.json())
        .then(files => {
          const el = document.getElementById('files');
          if (!Array.isArray(files) || files.length === 0) {
            el.innerHTML = '<span style="color:#757575;">No CSV logs found.</span>';
            return;
          }
          el.innerHTML = files
            .map(f => `<a class="file-link" href="/download?file=${encodeURIComponent(f.name)}">${f.name} (${f.size} B)</a>`)
            .join('');
        })
        .catch(err => {
          console.log(err);
          document.getElementById('files').innerHTML = '<span style="color:#FF5252;">Failed to load file list.</span>';
        });
    }

    function loadConfig() {
      fetch('/config/get').then(r => r.json()).then(c => {
        document.getElementById('cfgChem').value = c.chem;
        document.getElementById('cfgSeries').value = c.series;
        document.getElementById('cfgAh').value = c.ah;
        document.getElementById('cfgCut').value = c.cut > 0 ? c.cut : "";
        document.getElementById('cfgOc').value = c.oc;
        document.getElementById('cutInfo').innerText =
          `Pack cutoff: ${c.packCutoff} V (${c.cells} cells × ${c.cutPerCell} V/cell)`;
      }).catch(err => console.log(err));
    }

    function saveConfig() {
      const chem   = document.getElementById('cfgChem').value;
      const series = document.getElementById('cfgSeries').value;
      const ah     = document.getElementById('cfgAh').value;
      const cut    = document.getElementById('cfgCut').value || "0";
      const oc     = document.getElementById('cfgOc').value;
      if (!series || !ah || !oc) { alert("Series, capacity and overcurrent limit are required"); return; }
      const qs = new URLSearchParams({chem, series, ah, cut, oc}).toString();
      fetch('/config?' + qs)
        .then(async r => {
          const txt = await r.text();
          if (!r.ok) throw new Error(txt);
          alert("Settings saved.");
          loadConfig();
        })
        .catch(err => alert("Not saved: " + err.message));
    }

    function togglePause() {
      fetch('/control?action=pause').then(r => r.json()).then(d => {
        isPaused = d.paused;
        let btn = document.getElementById('pauseBtn');
        btn.innerText = isPaused ? "Resume Logging" : "Pause Logging";
        btn.className = isPaused ? "" : "pause";
      });
    }

    function resetSoc() {
      if (!confirm("Reset State of Charge to 100% and save to NVS?")) return;
      fetch('/control?action=resetsoc').then(r => r.json()).then(d => {
        if (d.soc !== undefined) {
          document.getElementById('soc').innerText = Number(d.soc).toFixed(1);
        }
        if (d.dah !== undefined) {
          document.getElementById('dah').innerText = Number(d.dah).toFixed(3);
        }
        if (d.dwh !== undefined) {
          document.getElementById('dwh').innerText = Number(d.dwh).toFixed(2);
        }
        updateTelemetry();
      });
    }

    setInterval(updateTelemetry, 1000);
    setInterval(loadFileList, 15000);
    loadFileList();
    loadConfig();
  </script>
</body>
</html>
)rawliteral";

#endif
#ifndef WEB_H
#define WEB_H

#include <Arduino.h>

const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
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
    .controls { max-width: 500px; margin: 15px auto; background: #1E1E1E; padding: 12px; border-radius: 8px; border: 1px solid #333; }
    input, button { width: 100%; padding: 10px; margin: 6px 0; border-radius: 6px; border: 1px solid #444; background: #2C2C2C; color: #FFF; font-size: 0.9rem; box-sizing: border-box; }
    button { background: #00E676; color: #000; font-weight: bold; cursor: pointer; border: none; }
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
    <hr style="border:0; border-top:1px solid #333; margin:10px 0;">
    <div class="card-title" style="margin-bottom:6px;">Pack Configuration</div>
    <input type="number" id="cfgV" placeholder="Nominal Voltage (V)" step="0.1">
    <input type="number" id="cfgAh" placeholder="Capacity (Ah)" step="0.1">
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
        document.getElementById('status').innerText = d.paused ? "PAUSED" : (d.rate === 1 ? "Active Logging (1 Hz)" : "Idle Logging (0.1 Hz)");
      }).catch(err => console.log(err));
    }

    function togglePause() {
      fetch('/control?action=pause').then(r => r.json()).then(d => {
        isPaused = d.paused;
        let btn = document.getElementById('pauseBtn');
        btn.innerText = isPaused ? "Resume Logging" : "Pause Logging";
        btn.className = isPaused ? "" : "pause";
      });
    }

    function saveConfig() {
      let v = document.getElementById('cfgV').value;
      let ah = document.getElementById('cfgAh').value;
      if(!v || !ah) { alert("Please enter valid numbers"); return; }
      fetch(`/config?v=${v}&ah=${ah}`).then(r => r.text()).then(res => {
        alert("Settings saved successfully!");
      });
    }

    function loadFileList() {
      fetch('/files').then(r => r.json()).then(list => {
        let html = "";
        list.forEach(f => {
          html += `<a class="file-link" href="/download?file=${f.name}">📄 ${f.name} (${f.size} bytes)</a>`;
        });
        document.getElementById('files').innerHTML = html || "No log files found.";
      });
    }

    setInterval(updateTelemetry, 1000);
    setInterval(loadFileList, 15000); 
    loadFileList();
  </script>
</body>
</html>
)rawliteral";

#endif
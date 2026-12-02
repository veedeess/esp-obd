// webpage.h (v12) — ESP-OBD WiFi page (Files mode): saved files (view/download/delete), firmware upload, status, Back to Bluetooth.
// The full gauge page is the Bluetooth page (index.html on GitHub Pages).
// Save this file as webpage.h in the sketch folder (the .ino includes it by that name).
#pragma once
#include <Arduino.h>

const char INDEX_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<meta name="theme-color" content="#000000">
<title>ESP-OBD files</title>
<style>
  :root {
    color-scheme: dark;
    --page: #000; --text: #fff; --muted: #b4b4b4;
    --btn: #3a3a3a; --btn-hi: #4a4a4a; --line: #6a6a6a; --rule: #2e2e2e;
    --on: #fff; --on-text: #000; --amber: #e0a030;
  }
  * { box-sizing: border-box; }
  html, body { margin: 0; background: var(--page); color: var(--text);
    font: 14px/1.4 ui-monospace, "SF Mono", Menlo, Consolas, "Liberation Mono", monospace; }
  body { padding: env(safe-area-inset-top, 0px) 6px calc(16px + env(safe-area-inset-bottom, 0px)); }
  header { position: sticky; top: 0; z-index: 5; background: var(--page); padding: 8px 2px 6px;
    border-bottom: 1px solid var(--line); }
  header h1 { font-size: 16px; margin: 0; }
  #stat { font-size: 12px; color: var(--muted); }
  button, select, input { font: inherit; color: var(--text); background: var(--btn);
    border: 1px solid var(--line); border-radius: 0; }
  button { padding: 8px 14px; min-height: 44px; cursor: pointer; }
  button:active { background: var(--btn-hi); }
  button:disabled { opacity: 0.45; cursor: default; }
  button:focus-visible, select:focus-visible, input:focus-visible { outline: 2px solid var(--on); outline-offset: 2px; }
  section { margin: 18px 2px 8px; }
  h2 { font-size: 15px; margin: 0 0 6px; }
  .bar { display: flex; flex-wrap: wrap; gap: 8px; align-items: center; justify-content: flex-end; margin: 10px 0; }
  .bar .grow { flex: 1; color: var(--muted); font-size: 12px; min-width: 40%; }
  .row { display: flex; align-items: center; justify-content: space-between; gap: 10px;
    padding: 8px 0; border-bottom: 1px solid var(--rule); }
  .row > span { flex: 1; }
  .hint { color: var(--muted); font-size: 12px; margin: 6px 0; }
  .files .row { flex-wrap: wrap; justify-content: flex-end; gap: 8px; }
  .files .name { flex: 1 1 100%; }
  .files .size { color: var(--muted); flex: 1; }
  .files a { text-decoration: none; }
  canvas { display: block; width: 100%; background: #000; }
  #vc { touch-action: pan-y; }
  #vRead { font-size: 12px; min-height: 2.8em; margin: 6px 0; }
  progress { width: 100%; height: 14px; accent-color: #e6e6e6; }
  input[type=file] { padding: 8px; width: 100%; }
  #toast { position: fixed; left: 50%; bottom: calc(16px + env(safe-area-inset-bottom, 0px));
    transform: translateX(-50%); background: var(--on); color: var(--on-text);
    padding: 6px 14px; display: none; z-index: 20; max-width: 90vw; }
  dl.sys { display: grid; grid-template-columns: auto 1fr; gap: 4px 12px; margin: 6px 0; }
  dl.sys dt { color: var(--muted); }
  dl.sys dd { margin: 0; }
</style>
</head>
<body>
<header>
  <h1>ESP-OBD files &amp; firmware</h1>
  <div id="stat">Connecting…</div>
</header>

<div id="logList">
  <section id="modeBox">
    <h2>Files mode</h2>
    <p class="hint" id="modeInfo">Bluetooth is off while the box is on WiFi. It goes back to Bluetooth by itself when this phone leaves the ESP-OBD WiFi, or after 10 minutes without using this page.</p>
    <div class="bar"><span class="grow" id="modeLeft"></span>
      <button type="button" id="btBtn">Back to Bluetooth</button></div>
  </section>

  <section>
    <h2>Saved files</h2>
    <div class="bar"><span class="grow" id="cardInfo">Reading card…</span>
      <button type="button" id="refreshLogs">Refresh</button></div>
    <div class="files" id="files"></div>
    <p class="hint">Recordings (.rec) hold the decoded log and every raw CAN frame together, in one file. View charts the decoded log. CSV and CAN text split a recording into a spreadsheet file and a candump text log (opens in SavvyCAN). Start and stop recordings with Record on the Bluetooth page.</p>
  </section>

  <section>
    <h2>Firmware update</h2>
    <input type="file" id="fwFile" accept=".bin,application/octet-stream" aria-label="Firmware .bin file">
    <div class="bar"><span class="grow" id="fwInfo">Pick an ESP-OBD .bin file</span>
      <button type="button" id="fwBtn" disabled>Upload</button></div>
    <progress id="fwProg" max="100" value="0" hidden></progress>
    <p class="hint">Stay on the ESP-OBD WiFi and keep the box powered until it says it's rebooting, about a minute. A bad or cut-off upload is rejected and the current firmware keeps running. The box restarts in Bluetooth mode.</p>
  </section>

  <section>
    <h2>Status</h2>
    <dl class="sys" id="sys"></dl>
  </section>
</div>

<section id="viewer" hidden>
  <div class="bar"><span class="grow" id="vName"></span><button type="button" id="vBack">Back</button></div>
  <canvas id="vc" aria-label="Log chart"></canvas>
  <div id="vRead"></div>
  <div class="bar">
    <button type="button" id="vLeft" aria-label="Earlier">◀</button>
    <button type="button" id="vOut" aria-label="Zoom out">−</button>
    <button type="button" id="vIn" aria-label="Zoom in">+</button>
    <button type="button" id="vRight" aria-label="Later">▶</button>
    <button type="button" id="vAll">All</button>
    <select id="vMarks" aria-label="Jump to mark"></select>
  </div>
</section>
<div id="toast" role="status"></div>

<script>
const $ = s => document.querySelector(s);
const dur = s => `${Math.floor(s / 60)}:${String(Math.floor(s % 60)).padStart(2, '0')}`;
function toast(msg) {
  const t = $('#toast'); t.textContent = msg; t.style.display = 'block';
  clearTimeout(toast.h); toast.h = setTimeout(() => t.style.display = 'none', 2200);
}

/* ================= status ================= */
let S = {}, btGone = false;
async function status() {
  try {
    S = await (await fetch('/status')).json();
    $('#stat').textContent = `${S.fw} · ${S.demo ? 'DEMO' : S.st} · ${S.log ? 'recording ' + S.log : 'not recording'}` +
      (S.sd ? '' : ' · no card');
    const rows = [['Firmware', S.fw], ['State', S.st], ['Transmit', S.tx ? 'on' : 'off (listen-only)'],
      ['Bluetooth', S.auto === 0 ? 'did not start: ' + (S.blerr || 'unknown') : S.bleOn === 0 ? 'off in Files mode' : S.ble ? 'phone connected' : 'not connected'],
      ['WiFi devices', S.cli], ['Bus', S.fps + ' frames/s'], ['SD card', S.sd ? 'ok' : 'none'],
      ['Free memory', S.heap != null ? Math.round(S.heap / 1024) + ' KB' : '—']];
    $('#sys').innerHTML = rows.map(r => `<dt>${r[0]}</dt><dd>${r[1]}</dd>`).join('');
    if (S.auto === 0) {
      $('#modeInfo').textContent = "Bluetooth didn't start this boot, so the box came up on WiFi instead. It stays on WiFi until you tap Back to Bluetooth, or the power cycles.";
      $('#modeLeft').textContent = '';
    } else if (S.left != null && !btGone) {
      const m = Math.ceil(S.left / 60);
      $('#modeLeft').textContent = `Back to Bluetooth in ${m} min if this page isn't used`;
    }
  } catch (e) { $('#stat').textContent = 'No connection to ESP-OBD'; }
}
setInterval(status, 3000);

$('#btBtn').addEventListener('click', async () => {
  $('#btBtn').disabled = true; btGone = true;
  try { await fetch('/bt'); } catch (e) {}
  $('#modeLeft').textContent = 'Restarting into Bluetooth. Leave this WiFi; the gauge page reconnects by itself.';
  toast('Box restarting into Bluetooth');
});

/* ================= firmware upload ================= */
$('#fwFile').addEventListener('change', e => {
  const f = e.target.files[0];
  $('#fwBtn').disabled = !f;
  $('#fwInfo').textContent = f ? `${f.name}, ${(f.size / 1048576).toFixed(2)} MB` : 'Pick an ESP-OBD .bin file';
});
$('#fwBtn').addEventListener('click', () => {
  const f = $('#fwFile').files[0];
  if (!f) return;
  if (!/\.bin$/i.test(f.name)) return toast('That isn\'t a .bin file');
  if (S.log && !confirm('A recording is running. It will be closed for the update. Continue?')) return;
  const fd = new FormData();
  fd.append('firmware', f, f.name);
  const x = new XMLHttpRequest();
  $('#fwBtn').disabled = true;
  $('#fwProg').hidden = false; $('#fwProg').value = 0;
  x.upload.onprogress = ev => {
    if (!ev.lengthComputable) return;
    const p = Math.round(ev.loaded / ev.total * 100);
    $('#fwProg').value = p;
    $('#fwInfo').textContent = p < 100 ? `Uploading ${p}%` : 'Checking and writing…';
  };
  x.onload = () => {
    $('#fwInfo').textContent = x.responseText || ('Error ' + x.status);
    if (x.status === 200) setTimeout(() => location.reload(), 8000);
    else $('#fwBtn').disabled = false;
  };
  x.onerror = () => { $('#fwInfo').textContent = 'Upload failed: connection lost'; $('#fwBtn').disabled = false; };
  x.open('POST', '/fw');
  x.send(fd);
});

/* ================= logs ================= */
async function loadLogs() {
  $('#cardInfo').textContent = 'Reading card…';
  try {
    const j = await (await fetch('/logs')).json();
    if (!j.sd) { $('#cardInfo').textContent = 'No SD card found'; $('#files').innerHTML = ''; return; }
    $('#cardInfo').textContent = `${j.usedMB} of ${j.totalMB} MB used`;
    const files = j.files.sort((a, b) => (b.t - a.t) || b.n.localeCompare(a.n));
    $('#files').innerHTML = files.length ? files.map(f => {
      const live = f.n === j.cur, isRec = f.n.endsWith('.rec');
      const isSum = f.n === 'drives.csv' || f.n === 'shifts.csv', isCsv = f.n.endsWith('.csv') && !isSum;
      const kb = f.s < 1048576 ? (f.s / 1024).toFixed(0) + ' KB' : (f.s / 1048576).toFixed(1) + ' MB';
      const kind = isRec ? 'recording' : f.n === 'drives.csv' ? 'drive summaries' : f.n === 'shifts.csv' ? 'shift log' : isCsv ? 'drive log' : 'CAN capture';
      return `<div class="row">
        <span class="name">${f.n}${live ? '  (recording now)' : ''}</span>
        <span class="size">${kind}, ${kb}</span>
        ${isCsv || isRec ? `<button type="button" data-view="${f.n}">View</button>` : ''}
        ${isRec ? `<button type="button" data-split="${f.n}" data-as="csv">CSV</button><button type="button" data-split="${f.n}" data-as="can">CAN text</button>` : ''}
        <a href="/dl?f=${encodeURIComponent(f.n)}&dl=1" download><button type="button" tabindex="-1">Download</button></a>
        ${live ? '' : `<button type="button" data-del="${f.n}">Delete</button>`}
      </div>`;
    }).join('') : '<p class="hint">No files yet. Tap Record on the Bluetooth page to start a recording.</p>';
    document.querySelectorAll('[data-del]').forEach(b => b.addEventListener('click', async () => {
      if (!confirm('Delete ' + b.dataset.del + '?')) return;
      await fetch('/del?f=' + encodeURIComponent(b.dataset.del));
      loadLogs();
    }));
    document.querySelectorAll('[data-view]').forEach(b => b.addEventListener('click', () => openViewer(b.dataset.view)));
    document.querySelectorAll('[data-split]').forEach(b => b.addEventListener('click', () => recSplit(b.dataset.split, b.dataset.as, b)));
  } catch (e) { $('#cardInfo').textContent = 'Couldn\'t read the card list'; }
}
$('#refreshLogs').addEventListener('click', loadLogs);

/* ================= recordings (.rec) ================= */
// Layout: "ESPOBDR1", u32 header length, header text (key=value lines), then records
// [type u8][t u32, 10 us units] + payload. See the firmware for the full list.
function recParse(buf) {
  const u8 = new Uint8Array(buf), dv = new DataView(buf), td = new TextDecoder();
  if (td.decode(u8.subarray(0, 8)) !== 'ESPOBDR1') throw new Error('not a recording');
  const hl = dv.getUint32(8, true), hdr = {};
  td.decode(u8.subarray(12, 12 + hl)).split('\n').forEach(l => { const k = l.indexOf('='); if (k > 0) hdr[l.slice(0, k)] = l.slice(k + 1); });
  const rows = [hdr.columns || 'ms'], frames = [], clocks = [];
  let o = 12 + hl, n = 0;
  while (o + 5 <= u8.length) {
    const type = u8[o], t = dv.getUint32(o + 1, true);
    let p = o + 5;
    if (type >= 1 && type <= 4) {
      const ext = type === 2 || type === 4, il = ext ? 4 : 2;
      if (p + il + 1 > u8.length) break;
      const id = ext ? dv.getUint32(p, true) : dv.getUint16(p, true), dlc = u8[p + il];
      if (p + il + 1 + dlc > u8.length) break;
      frames.push([t, id, ext, u8.subarray(p + il + 1, p + il + 1 + dlc)]);
      p += il + 1 + dlc; n++;
    } else if (type === 0x10 || type === 0x12) {
      if (p + 2 > u8.length) break;
      const L = dv.getUint16(p, true);
      if (p + 2 + L > u8.length) break;
      if (type === 0x10) rows.push(td.decode(u8.subarray(p + 2, p + 2 + L)));
      p += 2 + L;
    } else if (type === 0x11) { p += 2; }
    else if (type === 0x13) { if (p + 8 > u8.length) break; clocks.push([t, dv.getUint32(p, true), dv.getUint32(p + 4, true)]); p += 8; }
    else break;                                  // unknown or cut off: stop here
    o = p;
  }
  return { hdr, frames, clocks, csv: rows.join('\n') + '\n' };
}

function recCandump(R) {                          // "(sec.usec) can0 ID#DATA", wall time when known
  const clk = R.clocks.filter(c => c[1]).pop();
  const base = clk ? clk[1] * 1e6 + clk[2] - clk[0] * 10 : 0;
  const parts = [], H = '0123456789ABCDEF';
  let s = '';
  for (const [t, id, ext, d] of R.frames) {
    const us = base + t * 10, sec = Math.floor(us / 1e6), u = Math.round(us - sec * 1e6);
    let hex = '';
    for (const b of d) hex += H[b >> 4] + H[b & 15];
    s += `(${sec}.${String(u).padStart(6, '0')}) can0 ${id.toString(16).toUpperCase().padStart(ext ? 8 : 3, '0')}#${hex}\n`;
    if (s.length > 1 << 20) { parts.push(s); s = ''; }
  }
  parts.push(s);
  return parts;
}

async function recSplit(name, as, btn) {
  const was = btn.textContent;
  btn.disabled = true; btn.textContent = 'Loading…';
  try {
    const R = recParse(await (await fetch('/dl?f=' + encodeURIComponent(name))).arrayBuffer());
    const base = name.replace(/\.rec$/, '');
    const blob = as === 'csv' ? new Blob([R.csv], { type: 'text/csv' }) : new Blob(recCandump(R), { type: 'text/plain' });
    const a = document.createElement('a');
    a.href = URL.createObjectURL(blob); a.download = base + (as === 'csv' ? '.csv' : '_can.log');
    document.body.appendChild(a); a.click(); a.remove();
    setTimeout(() => URL.revokeObjectURL(a.href), 10000);
  } catch (e) { toast('Couldn\'t split ' + name); }
  btn.disabled = false; btn.textContent = was;
}

/* ================= log viewer ================= */
const V = { R: null, t0: 0, t1: 1, a: 0, b: 1, cur: null, marks: [], drag: false };
const LANES = [
  { label: 'RPM', ch: [['rpm', '#ffffff']], min: 0, max: 7000 },
  { label: 'MPH', ch: [['mph', '#ffffff']], min: 0, max: 0 },
  { label: 'Throttle %', ch: [['tps', '#ffffff']], min: 0, max: 100 },
  { label: 'Forward g (+ = speeding up)', ch: [['lon', '#ffffff']], min: -1, max: 1 },
  { label: 'Lateral g (+ = left)', ch: [['lat', '#ffffff']], min: -1, max: 1 },
];
const fmtT = ms => dur(Math.max(0, ms) / 1000);

function closeViewer() { $('#viewer').hidden = true; $('#logList').hidden = false; V.R = null; }

async function openViewer(name) {
  $('#logList').hidden = true; $('#viewer').hidden = false;
  $('#vName').textContent = name + ', loading…';
  $('#vRead').textContent = '';
  try {
    let txt, extra = '';
    if (name.endsWith('.rec')) {
      const R = recParse(await (await fetch('/dl?f=' + encodeURIComponent(name))).arrayBuffer());
      txt = R.csv; extra = `, ${R.frames.length.toLocaleString('en-US')} CAN frames`;
    } else txt = await (await fetch('/dl?f=' + encodeURIComponent(name))).text();
    if (!parseLog(txt)) { $('#vName').textContent = name + ' has no data yet'; return; }
    $('#vName').textContent = name + extra;
  } catch (e) { $('#vName').textContent = 'Couldn\'t load ' + name; return; }
  vSet(V.t0, V.t1 - V.t0);
}

function parseLog(txt) {
  const lines = txt.split('\n');
  const hdr = lines[0].trim().split(',');
  const at = n => hdr.indexOf(n);
  const cols = { t: at('ms'), rpm: at('rpm'), mph: at('mph'), tps: at('tps_pct'), lon: at('lon_g'), lat: at('lat_g'), gear: at('gear') };
  const mc = at('mark');
  const R = {}; Object.keys(cols).forEach(k => R[k] = []);
  V.marks = [];
  for (let i = 1; i < lines.length; i++) {
    const f = lines[i].split(',');
    if (f.length < 3) continue;
    const t = parseFloat(f[cols.t]);
    if (isNaN(t)) continue;
    for (const k in cols) R[k].push(cols[k] >= 0 && f[cols[k]] !== undefined && f[cols[k]] !== '' ? parseFloat(f[cols[k]]) : NaN);
    if (mc >= 0 && f[mc] && f[mc].trim() !== '') V.marks.push({ t, n: parseInt(f[mc]) });
  }
  if (R.t.length < 2) return false;
  V.R = R; V.t0 = R.t[0]; V.t1 = Math.max(R.t[R.t.length - 1], V.t0 + 1000); V.cur = null;
  $('#vMarks').innerHTML = `<option value="">${V.marks.length ? 'Jump to mark' : 'No marks'}</option>` +
    V.marks.map((m, i) => `<option value="${i}">Mark ${m.n} at ${fmtT(m.t - V.t0)}</option>`).join('');
  return true;
}

function idxAt(t) {
  const T = V.R.t; let lo = 0, hi = T.length - 1;
  while (lo < hi) { const m = (lo + hi) >> 1; if (T[m] < t) lo = m + 1; else hi = m; }
  return lo;
}

function vDraw() {
  const cv = $('#vc'), cssW = cv.clientWidth;
  if (!cssW || !V.R) return;
  const H = 480, dpr = window.devicePixelRatio || 1, W = cssW, axis = 18;
  cv.width = Math.round(cssW * dpr); cv.height = Math.round(H * dpr); cv.style.height = H + 'px';
  const g = cv.getContext('2d');
  g.setTransform(dpr, 0, 0, dpr, 0, 0);
  g.fillStyle = '#000'; g.fillRect(0, 0, W, H);
  g.font = '11px ui-monospace, Menlo, Consolas, monospace';
  const laneH = (H - axis) / LANES.length, span = V.b - V.a;
  const X = t => (t - V.a) / span * (W - 1);
  const i0 = Math.max(0, idxAt(V.a) - 1), i1 = Math.min(V.R.t.length - 1, idxAt(V.b) + 1);
  const dense = (i1 - i0) > W;
  LANES.forEach((L, li) => {
    const y0 = li * laneH, top = y0 + 18, bot = y0 + laneH - 4;
    let max = L.max;
    if (!max) { max = 10; for (const v of V.R.mph) if (v > max) max = v; max = Math.ceil(max / 10) * 10; }
    const Y = v => bot - (Math.max(L.min, Math.min(max, v)) - L.min) / (max - L.min) * (bot - top);
    g.fillStyle = '#3a3a3a'; g.fillRect(0, y0, W, 1);
    if (L.min < 0) { g.fillStyle = '#262626'; g.fillRect(0, Math.round(Y(0)), W, 1); }
    g.fillStyle = '#b4b4b4'; g.textAlign = 'left'; g.fillText(L.label, 4, y0 + 13);
    g.textAlign = 'right'; g.fillText(L.min < 0 ? '±1' : String(max), W - 4, y0 + 13); g.textAlign = 'left';
    for (const [key, col] of L.ch) {
      const A = V.R[key];
      g.fillStyle = col; g.strokeStyle = col; g.lineWidth = 1.5;
      if (dense) {
        const mn = new Float32Array(W).fill(Infinity), mx = new Float32Array(W).fill(-Infinity);
        for (let i = i0; i <= i1; i++) {
          const v = A[i]; if (isNaN(v)) continue;
          const c = Math.round(X(V.R.t[i])); if (c < 0 || c >= W) continue;
          if (v < mn[c]) mn[c] = v; if (v > mx[c]) mx[c] = v;
        }
        for (let c = 0; c < W; c++) if (mn[c] !== Infinity) { const ya = Y(mx[c]), yb = Y(mn[c]); g.fillRect(c, ya, 1, Math.max(1.5, yb - ya)); }
      } else {
        g.beginPath(); let pen = false;
        for (let i = i0; i <= i1; i++) {
          const v = A[i]; if (isNaN(v)) { pen = false; continue; }
          const x = X(V.R.t[i]), y = Y(v);
          if (pen) g.lineTo(x, y); else g.moveTo(x, y);
          pen = true;
        }
        g.stroke();
      }
    }
  });
  g.fillStyle = '#e0a030';
  for (const m of V.marks) {
    if (m.t < V.a || m.t > V.b) continue;
    const x = Math.round(X(m.t));
    g.fillRect(x, 0, 1, H - axis);
    g.fillText('M' + m.n, x + 3, H - axis - 4);
  }
  g.fillStyle = '#b4b4b4';
  g.fillText(fmtT(V.a - V.t0), 4, H - 5);
  g.textAlign = 'right'; g.fillText(fmtT(V.b - V.t0), W - 4, H - 5); g.textAlign = 'left';
  if (V.cur != null) { g.fillStyle = '#ffffff'; g.fillRect(Math.round(X(V.cur)), 0, 1, H - axis); }
}

function vReadout() {
  if (V.cur == null) { $('#vRead').textContent = 'Drag across the chart to read values.'; return; }
  const i = idxAt(V.cur), R = V.R, f = (v, d = 0) => isNaN(v) ? '—' : v.toFixed(d);
  $('#vRead').textContent = `${fmtT(R.t[i] - V.t0)}   ${f(R.rpm[i])} rpm   ${f(R.mph[i])} mph   gear ${R.gear[i] > 0 ? R.gear[i] : '—'}   ` +
    `throttle ${f(R.tps[i])}%   lon ${f(R.lon[i], 2)} g   lat ${f(R.lat[i], 2)} g`;
}

function vSet(a, span) {
  span = Math.min(V.t1 - V.t0, span);
  a = Math.max(V.t0, Math.min(V.t1 - span, a));
  V.a = a; V.b = a + span;
  vDraw(); vReadout();
}
function vZoom(f) {
  const span = Math.max(5000, (V.b - V.a) * f), c = V.cur ?? (V.a + V.b) / 2;
  vSet(c - span / 2, span);
}
const vc = $('#vc');
function vPoint(e) {
  const r = vc.getBoundingClientRect();
  V.cur = V.a + Math.max(0, Math.min(1, (e.clientX - r.left) / r.width)) * (V.b - V.a);
  vDraw(); vReadout();
}
vc.addEventListener('pointerdown', e => { if (!V.R) return; V.drag = true; vPoint(e); });
vc.addEventListener('pointermove', e => { if (V.drag) vPoint(e); });
['pointerup', 'pointercancel', 'pointerleave'].forEach(ev => vc.addEventListener(ev, () => V.drag = false));
$('#vIn').addEventListener('click', () => V.R && vZoom(0.5));
$('#vOut').addEventListener('click', () => V.R && vZoom(2));
$('#vLeft').addEventListener('click', () => V.R && vSet(V.a - (V.b - V.a) / 2, V.b - V.a));
$('#vRight').addEventListener('click', () => V.R && vSet(V.a + (V.b - V.a) / 2, V.b - V.a));
$('#vAll').addEventListener('click', () => V.R && vSet(V.t0, V.t1 - V.t0));
$('#vBack').addEventListener('click', () => { closeViewer(); loadLogs(); });
$('#vMarks').addEventListener('change', e => {
  const m = V.marks[e.target.value];
  e.target.value = '';
  if (!m) return;
  const span = Math.min(V.b - V.a, 60000);
  V.cur = m.t;
  vSet(m.t - span / 2, span);
});

/* ================= start ================= */
window.addEventListener('resize', () => { if (V.R) vDraw(); });
status();
loadLogs();
</script>
</body>
</html>
)rawliteral";

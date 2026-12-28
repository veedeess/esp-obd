/* ===== PREVIEW ONLY: a fake ESP-OBD so the page runs with no box attached =====
   Keep it in step with the firmware: FW below, /cfg keys, live packet, strip drawing, /canids. */
const FW = '2026-12-28 v45';
const CFG = { rpmLo: 1000, rpmHi: 6500, shift: 6200, bri: 40, briNight: 6, night: 0, flip: 0, flash: 1, dots: 1,
  k: [240, 122, 76, 56, 45], fwd: 1, flipZ: 0, logHz: 10, demo: 1, autoDim: 1, lat: 42.73, lon: -84.55, canTx: 0,
  motion: 0, tachW: 1, gearW: 1, colors: 0, tachCol: '#ffffff', gearCol: '#ff0000', stripOff: 0, tcAuto: 0,
  upOn: 1, upRpm: 2200, upSec: 20, upPedal: 30, upMph: 5, upHz: 2, upPedalMin: 5,
  tireSel: 1, tireAdj0: 0, tireAdj1: 2, tpOn: 1, tpLim: 0.25 };
const S = { mph: 0, g: 0, phase: 0, phaseT: 0, last: performance.now(), lon: 0, lat: 0 };
const DTC = { stored: ['P0133'], pending: ['P0171'], perm: [], mil: 1, busyUntil: 0, res: null, msg: '' };
let LAST = null;
const TC = { on: 1, req: 0, n: 0 };        // v27 traction control: 1 on; req 1 sending, 2 confirmed, 3 not accepted

function simGear(rpm, mph) {
  if (mph < 8 || rpm < 600) return 0;
  let best = 0, err = 0.07;
  CFG.k.forEach((k, i) => { const e = Math.abs(rpm / mph / k - 1); if (e < err) { err = e; best = i + 1; } });
  return best;
}

/* timers: same rules as the firmware */
const TM = { st: 0, stopSince: 0, tStart: 0, t30: null, t60: null, b60: null, t8: null, trap8: null, dist: 0, vmax: 0,
  roll: [{ lo: 30, hi: 50, on: false, t0: 0, val: null }, { lo: 50, hi: 70, on: false, t0: 0, val: null }],
  brk: false, bT0: 0, bD: 0, bMin: 0, b60ft: null, b60s: null, pv: -1, pt: 0 };
const cross = (t1, v1, t2, v2, x) => v2 === v1 ? t2 : t1 + (x - v1) / (v2 - v1) * (t2 - t1);
function startRun(t) { Object.assign(TM, { tStart: t, t30: null, t60: null, t8: null, trap8: null, dist: 0, vmax: 0, st: 2 }); }
function timerStep(v, t, lon) {
  if (TM.st === 1 && lon > 0.15) startRun(t);
  const v0 = TM.pv, tp = TM.pt, dt = v0 >= 0 ? (t - tp) / 1000 : 0;
  TM.pv = v; TM.pt = t;
  const stopped = v < 0.3;
  if (TM.st === 0) { if (stopped) { if (!TM.stopSince) TM.stopSince = t; if (t - TM.stopSince > 1000) TM.st = 1; } else TM.stopSince = 0; }
  else if (TM.st === 1) { if (!stopped) startRun(t); }
  else {
    TM.dist += (v0 + v) / 2 * dt * 1.46667; TM.vmax = Math.max(TM.vmax, v);
    if (TM.t30 == null && v >= 30) TM.t30 = (t - TM.tStart) / 1000;
    if (TM.t60 == null && v >= 60) { TM.t60 = (t - TM.tStart) / 1000; if (TM.b60 == null || TM.t60 < TM.b60) TM.b60 = TM.t60; }
    if (TM.t8 == null && TM.dist >= 660) { TM.t8 = (t - TM.tStart) / 1000; TM.trap8 = v; }
    if (TM.t8 != null && TM.t60 != null) { TM.st = 0; TM.stopSince = 0; }
    else if (v < TM.vmax - 5) { TM.st = 0; TM.stopSince = 0; }
  }
  if (dt <= 0) return;
  for (const r of TM.roll) {
    if (!r.on) { if (v0 < r.lo && v >= r.lo) { r.on = true; r.t0 = cross(tp, v0, t, v, r.lo); } }
    else if (v < r.lo - 1) r.on = false;
    else if (v >= r.hi) { r.val = (cross(tp, v0, t, v, r.hi) - r.t0) / 1000; r.on = false; }
  }
  if (!TM.brk) { if (v0 >= 60 && v < 60) { TM.brk = true; TM.bT0 = cross(tp, v0, t, v, 60); TM.bD = 0; TM.bMin = 0; } }
  else {
    TM.bD += (v0 + v) / 2 * dt * 1.46667; TM.bMin = Math.min(TM.bMin, lon);
    if (v > v0 + 1.5) TM.brk = false;
    else if (stopped) { if (TM.bMin < -0.35) { TM.b60ft = TM.bD; TM.b60s = (t - TM.bT0) / 1000; } TM.brk = false; }
  }
}

const SM = { spd: 0, vis: [0, 0, 0, 0, 0], rpmS: 0, holdT: null, holdG: [null, null, null, null, null] };
const GLIDE_HOLD = 0.25;
function stripHex(rpm, mph, gear, now) {          // same drawing rules as firmware v44 (stripTick, band)
  const N = 80, px = Array.from({ length: N }, () => [0, 0, 0]);
  const bri = (CFG.night ? CFG.briNight : CFG.bri) / 255;
  const put = (i, c, a, top) => {
    if (i < 0 || i >= N) return;
    if (CFG.flip) i = N - 1 - i;
    px[i] = px[i].map((o, k) => Math.min(255, top ? Math.round(o + (c[k] - o) * a) : o + Math.round(c[k] * a)));
  };
  const band = (p, w, c, top, key, g) => {
    const L = p - (w - 1) / 2;
    if (+CFG.motion === 0) {
      let h = g == null ? SM[key] : SM[key][g];
      if (h == null || Math.abs(L - h) > 0.75) h = Math.round(L);
      if (g == null) SM[key] = h; else SM[key][g] = h;
      for (let k = 0; k < w; k++) put(h + k, c, 1, top);
      return;
    }
    const n = Math.round(Math.max(...c));            // glide (v34): dead zone, and steps the LEDs can show
    let h = g == null ? SM[key] : SM[key][g];
    if (n < 1) h = null;
    else if (h == null) h = L;
    else if (L > h + GLIDE_HOLD) h = L - GLIDE_HOLD;
    else if (L < h - GLIDE_HOLD) h = L + GLIDE_HOLD;
    if (g == null) SM[key] = h; else SM[key][g] = h;
    if (h == null) return;
    const Lq = Math.round(h * n) / n, R = Lq + w;
    for (let j = Math.floor(Lq); j < R; j++) {
      const a = (Math.round(Math.min(R, j + 1) * n) - Math.round(Math.max(Lq, j) * n)) / n;
      if (a > 0) put(j, c, a, top);
    }
  };
  const hex = h => [1, 3, 5].map(i => parseInt(h.substr(i, 2), 16));
  const pos = r => (r - CFG.rpmLo) * (N - 1) / (CFG.rpmHi - CFG.rpmLo);
  const COL = [[255, 0, 0], [255, 90, 0], [255, 220, 0], [0, 255, 40], [0, 90, 255]];
  const two = +CFG.colors === 1;
  const up = !!window.FAKEBOX?.up, upG = up ? gear : -1;       // v36: tach and next gear's dot blink together
  const upDark = up && !!(Math.floor(now / (500 / CFG.upHz)) & 1);
  if (CFG.flash && rpm >= CFG.shift) {
    if (Math.floor(now / 60) & 1) for (let i = 0; i < N; i++) put(i, [255 * bri, 0, 0], 1, false);
  } else {
    const cur = gear - 1;
    SM.spd += (mph - SM.spd) * 0.15;
    for (let g = 0; g < 5; g++) {
      const want = (CFG.dots && mph > 3 && g !== cur && !(CFG.dots == 2 && cur >= 0 && Math.abs(g - cur) !== 1)) || g === upG;
      SM.vis[g] += ((want ? 1 : 0) - SM.vis[g]) * 0.12;
      const p = pos(SM.spd * CFG.k[g]);
      if (SM.vis[g] < 0.01 || p < 0 || p > N - 1) { SM.holdG[g] = null; continue; }
      if (g === upG && upDark) continue;
      const s = bri * 0.6 * SM.vis[g], base = two ? hex(CFG.gearCol) : COL[g];
      band(p, +CFG.gearW, base.map(v => v * s), false, 'holdG', g);
    }
    SM.rpmS = (+CFG.motion === 1 && SM.rpmS > 0) ? SM.rpmS + (rpm - SM.rpmS) * 0.35 : rpm;
    if (rpm >= 500 && !upDark) {
      const p = Math.max(0, Math.min(N - 1, pos(SM.rpmS)));
      band(p, +CFG.tachW, (two ? hex(CFG.tachCol) : [255, 255, 255]).map(v => v * bri), two, 'holdT');
    } else if (!upDark) SM.holdT = null;
  }
  if (CFG.stripOff) return '000000'.repeat(N);
  return px.map(c => c.map(v => v.toString(16).padStart(2, '0')).join('')).join('');
}

/* one physics step, shared by the live feed and the fake log files */
function physics(st, dt, now) {
  const accel = [6.5, 4.0, 2.6, 1.8, 1.2];
  let lonT = 0;
  switch (st.phase) {
    case 0: st.mph = 0; st.g = 0; if (now - st.phaseT > 4000) { st.phase = 1; st.phaseT = now; } break;
    case 1:
      st.mph += accel[st.g] * dt; lonT = accel[st.g] / 21.9;
      if (st.g < 4 && st.mph * CFG.k[st.g] >= CFG.shift - 150) { st.g++; st.lon = -0.05; }
      if (st.mph >= 72) { st.phase = 2; st.phaseT = now; }
      break;
    case 2: if (now - st.phaseT > 5000) { st.phase = 3; st.phaseT = now; } break;
    case 3:
      st.mph -= 9 * dt; lonT = -9 / 21.9;
      if (st.g > 0 && st.mph * CFG.k[st.g] < 1900) st.g--;
      if (st.mph <= 0) { st.mph = 0; st.phase = 0; st.phaseT = now; }
      break;
  }
  st.lon += (lonT - st.lon) * 0.2;
  st.lat += ((st.phase === 2 ? 0.55 * Math.sin(now / 900) : 0.08 * Math.sin(now / 2300)) - st.lat) * 0.15;
  let rpm = st.mph < 1 ? 820 : Math.max(1100, st.mph * CFG.k[st.g]);
  rpm += Math.random() * 30 - 15;
  const mph = Math.round(st.mph / 0.621371) * 0.621371;
  return { rpm, mph, tps: st.phase === 1 ? 82 : st.phase === 2 ? 18 : 0 };
}

const REC = { on: false, start: 0, n: 13, marks: 0 };
const recName = () => `rec_2026-11-04_${String(1800 + REC.n).slice(-4)}.rec`;

function sim() {
  const now = performance.now();
  const dt = Math.min(0.1, (now - S.last) / 1000); S.last = now;
  const p = physics(S, dt, now);
  const gear = simGear(p.rpm, p.mph);
  timerStep(p.mph, now, S.lon);
  const r = (v, d) => v == null ? null : +v.toFixed(d);
  LAST = {
    rpm: Math.round(p.rpm), mph: Math.round(p.mph), ect: 196, iat: 74,
    adv: r(S.phase === 1 ? 8 + p.rpm / 400 : 26, 1), tps: p.tps,
    load: S.phase === 1 ? 88 : S.phase === 2 ? 32 : 18, volt: r(14.1 + Math.random() * 0.2, 2),
    stft: r(2 * Math.sin(now / 700), 1), ltft: 1.6,
    lon: r(S.lon + (Math.random() - 0.5) * 0.02, 2), lat: r(S.lat + (Math.random() - 0.5) * 0.02, 2),
    t30: r(TM.t30, 2), t60: r(TM.t60, 2), b60: r(TM.b60, 2), t8: r(TM.t8, 2), trap8: r(TM.trap8, 0),
    r35: r(TM.roll[0].val, 2), r57: r(TM.roll[1].val, 2), b60ft: r(TM.b60ft, 0), b60s: r(TM.b60s, 2),
    mil: DTC.mil, dtcn: DTC.stored.length, sun: 14.2, dim: 0, lo: CFG.canTx ? 0 : 1, berr: 0, ot: 0, bcr: 1,
    gear, st: 'RUN', fps: 1840, tm: TM.st, log: REC.on ? recName() : '', brkOk: 1,
    sd: 1, imu: 1, demo: CFG.demo, night: CFG.night, ts: 1,
    px: stripHex(p.rpm, p.mph, gear, now),
    mode: 'Hotspot', ssid: 'ESP-OBD', ip: '192.168.4.1', host: 'esp-obd.local', cli: 1, fw: window.FAKEBOX?.fw || FW, dg: (MODS.scanAt || performance.now() < MODS.busyUntil) ? 1 : 0
  };
  const F = window.FAKEBOX || {};                       // v39: mpg, outside temperature, balance (FAKEBOX.bal / .oat override)
  LAST.gph = F.gph ?? [0.2, 3.9, 1.9, 0][S.phase];
  LAST.mpg = p.mph < 3 ? null : LAST.gph < 0.02 ? 99.9 : Math.min(99.9, p.mph / LAST.gph);
  LAST.oat = F.oat ?? 41;
  if (F.volt !== undefined) LAST.volt = F.volt;          // v40: FAKEBOX.volt / .vlow / .bat
  LAST.bal = F.bal !== undefined ? F.bal : S.phase === 2 ? Math.round(12 * Math.sin(now / 1300)) : null;
  if (REC.on) LAST.lsec = Math.floor((now - REC.start) / 1000);
  if (!CFG.canTx) { LAST.adv = LAST.stft = LAST.ltft = null; }   // polled-only: need Transmit (volts are broadcast since v40)
  if (LAST.volt != null) LAST.volt = Math.round(LAST.volt * 10) / 10;
  return LAST;
}

/* a fake drive log: a few laps of the same drive cycle at 10 rows/s, with marks */
function fakeCsv(seconds) {
  const st = { mph: 0, g: 0, phase: 0, phaseT: 0, lon: 0, lat: 0 };
  let out = 'ms,rpm,mph,coolant_F,iat_F,adv_deg,tps_pct,load_pct,volts,stft_pct,ltft_pct,gear,lon_g,lat_g,mark\n';
  let mark = 0;
  for (let t = 0; t <= seconds * 1000; t += 100) {
    const p = physics(st, 0.1, t);
    const gear = simGear(p.rpm, p.mph);
    const m = (t > 0 && t % 47000 === 0) ? String(++mark) : '';
    out += `${t},${Math.round(p.rpm)},${Math.round(p.mph)},196,74,${(st.phase === 1 ? 8 + p.rpm / 400 : 26).toFixed(1)},${p.tps},40,14.2,1.0,1.6,${gear},${st.lon.toFixed(3)},${st.lat.toFixed(3)},${m}\n`;
  }
  return out;
}

const LOGS = { sd: 1, totalMB: 30436, usedMB: 42, files: [
  { n: '2026-11-03_1745.csv', s: 1490000, t: 1762206300 },
  { n: 'can_2026-11-03_1802.log', s: 4810000, t: 1762207320 },
  { n: '2026-11-02_0812.csv', s: 2861000, t: 1762085520 } ] };

const FAKE_MODS = [
  { a: '720', n: 'IPC (cluster)', pn: 'D2BT-10849-AA' }, { a: '730', n: 'PSCM (steering)', pn: 'C1BC-3D070-AB' },
  { a: '737', n: 'RCM (airbag)', pn: 'D2BT-14B321-AC' }, { a: '760', n: 'ABS', pn: 'D2B1-2C405-AD' },
  { a: '7E0', n: 'PCM (engine)', pn: 'DA8A-12A650-AE' } ];
const FAKE_CODES = { '760': [{ c: 'C1145:24', s: 'stored' }], '720': [{ c: 'U0151:00', s: 'history' }],
  '7E0': [{ c: 'P0133:00', s: 'stored, lamp on' }, { c: 'P0171:00', s: 'pending' }] };
const MODS = { list: [], msg: '', scanAt: 0, busyUntil: 0 };
const FAKE_IDS = [0x070, 0x080, 0x090, 0x0C8, 0x200, 0x201, 0x202, 0x204, 0x213, 0x217, 0x230, 0x240, 0x250, 0x290,
  0x2A0, 0x380, 0x3A0, 0x3B3, 0x420, 0x430, 0x433, 0x4B0, 0x4C0, 0x7E8];
const idBytes = {};
FAKE_IDS.forEach(i => idBytes[i] = Array.from({ length: 8 }, () => Math.floor(Math.random() * 256)));
function fakeIds() {
  const L = LAST || { rpm: 820, mph: 0, tps: 0 };
  return FAKE_IDS.map((i, k) => {
    const b = idBytes[i].slice(), old = idBytes[i];
    if (i === 0x201) { const r = Math.round(L.rpm * 4); b[0] = r >> 8; b[1] = r & 255; b[4] = Math.round(L.mph * 2); }
    if (i === 0x204) b[1] = Math.round(L.tps * 2.5);
    if (i === 0x213) b[7] = (b[7] + 1) & 15;
    if (i === 0x420 && Math.random() < 0.2) b[3] ^= 1;
    let c = 0; b.forEach((v, j) => { if (v !== old[j]) c |= 1 << j; });
    idBytes[i] = b;
    return { i, d: b.map(v => v.toString(16).toUpperCase().padStart(2, '0')).join(''), r: [10, 20, 50, 100][k % 4], c };
  });
}

const fakeApi = async (url, opt = {}) => {
  const u = String(url), path = u.split('?')[0], q = new URLSearchParams(u.split('?')[1] || '');
  const reply = (o, ok = true) => ({ ok, _o: o, json: async () => o, text: async () => (typeof o === 'string' ? o : 'ok') });
  await new Promise(r => setTimeout(r, 60));
  if (path === '/save') {
    for (const [k, v] of new URLSearchParams(opt.body)) { if (/^k[1-5]$/.test(k)) CFG.k[+k[1] - 1] = +v; else if (/Col$/.test(k)) CFG[k] = v; else CFG[k] = +v; }
    if (new URLSearchParams(opt.body).has('tireSel')) window.FAKEBOX.tp = [0, 0, 15, 0, 0, 0, 0];   // other tires: nothing learned
    return reply(CFG);
  }
  if (path === '/cfg') return reply(CFG);
  if (path === '/tank') {                            // v32: "I filled up" starts a new tank at the current level
    const FB = window.FAKEBOX;
    if (q.has('fill')) {
      if (!FB.fuel) return reply('No fuel reading (key on?)', false);
      FB.tank = [0, 0, 0, FB.tank[2] || FB.tank[3], FB.fuel.pct * 0.124 * (FB.tank[2] || FB.tank[3])];
    }
    const [mi, used, mpg, last, range] = FB.tank;
    return reply({ raw: 120, start: 120, low: 120, mi, used, mpg, last, range });
  }
  if (path === '/tires') {                           // v44: ?learn=1 starts learning these tires
    const FB = window.FAKEBOX;
    if (q.has('learn')) FB.tp = [1, 0, 15, 0, 0, 0, 0];
    return reply({ st: FB.tp[0], n: FB.tp[1], need: FB.tp[2], warn: FB.tp[3], front: FB.tp[5], rear: FB.tp[6] });
  }
  if (path === '/tc') {                              // v27: a request flips TC ~150 ms later, like the ABS module
    if (q.has('set')) {
      if (!CFG.canTx) return reply('Needs Transmit on (Setup, Car connection)', false);
      if (TC.req === 1) return reply('Already sending', false);
      const want = +q.get('set'); TC.req = 1;
      setTimeout(() => { TC.on = want; TC.req = 2; TC.n++; }, 150);
    }
    return reply({ tc: TC.on, busy: TC.req === 1 ? 1 : 0, msg: '', auto: CFG.tcAuto });
  }
  if (path === '/log') {
    const on = q.get('on') === '1';
    if (on && !REC.on) { REC.on = true; REC.n++; REC.start = performance.now(); REC.marks = 0; }
    if (!on && REC.on) { REC.on = false; LOGS.files.unshift({ n: recName(), s: Math.round((performance.now() - REC.start) * 0.9), t: Date.now() / 1000 }); }
    return reply({ log: REC.on ? recName() : '' });
  }
  if (path === '/mark') return REC.on ? reply({ mark: ++REC.marks }) : reply('Not logging', false);
  if (path === '/logs' || path === '/del') {
    if (path === '/del') LOGS.files = LOGS.files.filter(x => x.n !== q.get('f'));
    const f = LOGS.files.slice();
    if (REC.on) f.unshift({ n: recName(), s: Math.round((performance.now() - REC.start) * 0.9), t: Date.now() / 1000 });
    return reply({ ...LOGS, cur: REC.on ? recName() : '', files: f });
  }
  if (path === '/dl') return { ok: true, text: async () => fakeCsv(q.get('f') === recName() ? Math.max(5, (performance.now() - REC.start) / 1000) : 240) };
  if (path === '/t0') { Object.assign(TM, { b60: null, t30: null, t60: null, t8: null, trap8: null, b60ft: null, b60s: null }); TM.roll.forEach(r => r.val = null); return reply({}); }
  if (path === '/dtc') {
    const now = performance.now();
    if (q.has('read') || q.has('clear')) {
      DTC.busyUntil = now + 900; DTC.msg = '';
      if (q.has('clear')) { DTC.stored = []; DTC.pending = []; DTC.mil = 0; DTC.msg = 'Codes cleared'; }
      DTC.res = { stored: DTC.stored.slice(), pending: DTC.pending.slice(), perm: DTC.perm.slice() };
    }
    const busy = now < DTC.busyUntil ? 1 : 0;
    const r = DTC.res && !busy ? DTC.res : { stored: null, pending: null, perm: null };
    return reply({ busy, ...r, msg: busy ? '' : DTC.msg, mil: DTC.mil, n: DTC.stored.length });
  }
  if (path === '/mods') {
    const now = performance.now();
    if (q.has('scan')) { MODS.scanAt = now; MODS.list = []; MODS.msg = ''; }
    if (q.has('read') || q.has('clear')) {
      const a = q.get('read') || q.get('clear'), clear = q.has('clear');
      MODS.busyUntil = now + 700 * (a === 'all' ? MODS.list.length : 1);
      MODS.list.forEach(m => {
        if (a !== 'all' && m.a !== a) return;
        m.msg = clear ? 'Cleared' : '';
        m.codes = clear ? [] : (FAKE_CODES[m.a] || []);
      });
    }
    let busy = 0, prog = '';
    if (MODS.scanAt) {
      const t = now - MODS.scanAt;
      if (t < 1500) { busy = 1; prog = 'Listening to the bus'; }
      else if (t < 6000) {
        busy = 1; const id = 0x700 + Math.floor((t - 1500) / 4500 * 0xF7);
        MODS.list = FAKE_MODS.filter(m => parseInt(m.a, 16) <= id).map(m => ({ ...m, pn: '', codes: null, msg: '' }));
        prog = `Checking ${id.toString(16).toUpperCase()}, ${MODS.list.length} found`;
      } else if (t < 7500) { busy = 1; prog = 'Reading part numbers'; MODS.list = FAKE_MODS.map(m => ({ ...m, codes: null, msg: '' })); }
      else { MODS.scanAt = 0; MODS.list = FAKE_MODS.map(m => ({ ...m, codes: null, msg: '' })); MODS.msg = `Found ${MODS.list.length} modules`; }
    }
    if (!MODS.scanAt && now < MODS.busyUntil) { busy = 1; prog = 'Reading codes'; }
    const list = MODS.list.map(m => busy && !MODS.scanAt ? { ...m, codes: null } : m);
    return reply({ busy, prog, msg: busy ? '' : MODS.msg, mods: list });
  }
  if (path === '/canids') {
    const s = REC.on ? Math.floor((performance.now() - REC.start) / 1000) : 0;
    return reply({ fps: 1840, drop: 0, arb: 3, rt: 3, gu: 0, fe: 0, recf: REC.on ? recName() : '', recN: s * 1840, recS: s,
      lo: CFG.canTx ? 0 : 1, cst: 1, berr: 0, tec: 0, rec: 0, cmsg: '', ids: q.has('sum') ? [] : fakeIds() });   // v38: ?sum=1
  }
  if (path === '/selftest') return reply({ ok: 1, pins: 'ok', loop: 10, msg: 'Pass: TX/RX the right way round, and 10 of 10 frames looped back.' });
  return reply({});
};

/* ===== fake Bluetooth box: same framing and packet layout as the firmware ===== */
(() => {
  const SVC = '251bd19c-5681-4e39-a7d2-a72479e263ed', TXU = '9e4e5595-8349-4640-8bad-6d1fff01095c', RXU = '27ea4118-58eb-4fab-bd3b-70998e5e898f';
  const FB = window.FAKEBOX = { mtu: +(new URLSearchParams(location.search).get('mtu') || 517), paired: false, conn: false, subbed: false,
    q: [], reqs: [], log: [], remembered: !!new URLSearchParams(location.search).get('remember'),
    logs: LOGS, fuel: { pct: 59 }, tank: [154.2, 4.94, 31.2, 30.5, 228],
    econ: [0.94, 5.1, 1], balI: [340, 3, 1, 0.46, 38, 28, 0, 28, 4, 0.1, 0], bat: [12.3, 9.8], tp: [2, 15, 15, 0, 1, 0.02, -0.01],   // tp: v44 tires
    pids: [1, 0xBE3EA813, 0x80020001, 0xFED08480, 0] };   // v41: PID lists (made up past the first); v39: live mpg correction; seconds learned + last corner   // v32: tank = mi, gal used, mpg, last tank mpg, range
  const wait = ms => new Promise(r => setTimeout(r, ms));
  class Chr extends EventTarget {
    constructor(uuid) { super(); this.uuid = uuid; this.value = null; }
    async readValue() {
      if (!FB.conn) throw new DOMException('GATT Server is disconnected.', 'NetworkError');
      if (!FB.paired) { await wait(400); FB.paired = true; throw new DOMException('Authentication failed.', 'NetworkError'); }
      return new DataView(new TextEncoder().encode('ESP-OBD').buffer);
    }
    async startNotifications() { FB.subbed = true; return this; }
    async writeValueWithResponse(b) {
      if (!FB.conn) throw new DOMException('GATT Server is disconnected.', 'NetworkError');
      if (FB.writing) throw new DOMException('GATT operation already in progress.', 'NetworkError');
      FB.writing = true; await wait(8); FB.writing = false;
      FB.reqs.push(new TextDecoder().decode(b).slice(0, 255));
    }
  }
  const tx = new Chr(TXU), rx = new Chr(RXU);
  const svc = { getCharacteristic: async u => u === TXU ? tx : u === RXU ? rx : Promise.reject(new DOMException('No characteristic', 'NotFoundError')) };
  const dev = new EventTarget();
  Object.assign(dev, { id: 'fake', name: 'ESP-OBD',
    watchAdvertisements: async () => { dev.watchingAdvertisements = true; },
    forget: async () => { FB.remembered = false; } });
  const server = { device: dev, get connected() { return FB.conn; },
    connect: async () => { await wait(150); if (FB.off) throw new DOMException('Connection failed.', 'NetworkError'); FB.conn = true; FB.subbed = false; FB.q = []; return server; },
    disconnect: () => { if (!FB.conn) return; FB.conn = false; FB.subbed = false; dev.dispatchEvent(new Event('gattserverdisconnected')); },
    getPrimaryService: async u => u === SVC ? svc : Promise.reject(new DOMException('No service', 'NotFoundError')) };
  dev.gatt = server;
  FB.drop = () => server.disconnect();
  FB.powerOff = () => { FB.off = true; server.disconnect(); };
  FB.powerOn = () => { FB.off = false; if (dev.watchingAdvertisements) setTimeout(() => dev.dispatchEvent(new Event('advertisementreceived')), 300); };
  navigator.bluetooth = {
    requestDevice: async () => { await wait(100); FB.remembered = true; return dev; },
    getDevices: async () => FB.remembered ? [dev] : []
  };
  const ready = () => FB.conn && FB.subbed && FB.paired;
  function queue(kind, bytes, coalesce) {
    if (!ready()) return;
    if (coalesce) for (const m of FB.q) if (m.kind === kind && m.off === 0) { m.data = bytes; return; }
    if (FB.q.length >= 12) return;                    // BLE_QMAX
    FB.q.push({ kind, data: bytes, off: 0, frag: 0 });
  }
  function sendSome() {
    if (!ready()) { FB.q = []; return; }
    for (let sent = 0; sent < 24 && FB.q.length; sent++) {
      let k = FB.q.findIndex(m => m.kind === 1); if (k < 0) k = 0;
      const m = FB.q[k], room = Math.min(240, Math.max(FB.mtu, 23) - 5);   // same 240-byte cap as firmware v30
      const n = Math.min(room, m.data.length - m.off), last = m.off + n >= m.data.length;
      const buf = new Uint8Array(n + 2);
      buf[0] = m.kind; buf[1] = (m.frag & 0x3F) | (m.off === 0 ? 0x40 : 0) | (last ? 0x80 : 0);
      buf.set(m.data.subarray(m.off, m.off + n), 2);
      tx.value = new DataView(buf.buffer);
      tx.dispatchEvent(new Event('characteristicvaluechanged'));
      m.off += n; m.frag++;
      if (last) FB.q.splice(k, 1);
    }
  }
  function live(L) {
    const b = new DataView(new ArrayBuffer(FB.fwOld ? 77 : 85)); let o = 0;
    const i16 = (v, sc) => { b.setInt16(o, v == null ? -32768 : Math.max(-32767, Math.min(32767, Math.round(v * sc))), true); o += 2; };
    [['rpm', 1], ['mph', 10], ['ect', 1], ['iat', 1], ['adv', 10], ['tps', 1], ['load', 1], ['volt', 100], ['stft', 10], ['ltft', 10],
     ['lon', 1000], ['lat', 1000], ['t30', 100], ['t60', 100], ['b60', 100], ['t8', 100], ['trap8', 1], ['r35', 100], ['r57', 100],
     ['b60ft', 1], ['b60s', 100], ['sun', 10], ['dim', 100], ['lsec', 1], ['fps', 1], ['berr', 1]].forEach(([k, s]) => i16(L[k], s));
    b.setInt8(o++, L.gear); b.setUint8(o++, ['LISTEN', 'ENGINE OFF', 'RUN'].indexOf(L.st)); b.setUint8(o++, L.tm); b.setUint8(o++, L.dtcn);
    const f = (L.mil ? 1 : 0) | 2 | (L.lo << 2) | (L.ot << 3) | (L.bcr << 4) | (L.brkOk << 5) | (L.sd << 6) | (L.imu << 7) |
      (L.demo << 8) | (L.night << 9) | (L.ts << 10) | (L.dg << 11) | ((L.log ? 1 : 0) << 12);
    b.setUint16(o, f | ((FB.clutch ? 1 : 0) << 13) | ((L.lon < -0.15 ? 1 : 0) << 14) | (1 << 15), true); o += 2;
    b.setUint8(o++, FB.shiftN & 255);
    const brk = L.lon < -0.15;                       // fake MAP: vacuum at cruise, near outside at full throttle
    i16(L.rpm > 300 ? 28 + (L.tps || 0) * 0.68 : 98.6, 10);
    i16(brk ? Math.min(90, -L.lon * 160) : 0, 100);
    b.setUint8(o++, (TC.on ? 2 : 1) | (TC.req << 2) | ((TC.n & 15) << 4));   // v27: traction control
    const F = FB.fuel;                               // v32: fuel gallons x100, then % (+0x80 low), 0xFF = no reading
    i16(F ? F.pct * 12.4 / 100 : null, 100);
    b.setUint8(o++, F ? (Math.round(F.pct) | (F.pct <= 15 ? 0x80 : 0)) : 0xFF);
    const bl = L.bal;                                // v36: upshift reminder; v39: balance state in bits 1-2
    b.setUint8(o++, (FB.up ? 1 : 0) | ((bl == null ? 0 : bl >= 15 ? 1 : bl <= -15 ? 2 : 0) << 1) | ((FB.vlow || 0) << 3) | (FB.esc ? 0x20 : 0) | (FB.abs ? 0x40 : 0) | (CFG.tpOn && FB.tp[3] ? 0x80 : 0));   // v42: .esc / .abs
    i16(L.gph, 100); i16(L.mpg, 10); i16(FB.dmpg !== undefined ? FB.dmpg : 31.4, 10); i16(L.oat, 10);   // v39
    b.setInt8(o++, bl == null ? -128 : bl);
    if (!FB.fwOld) for (let k = 0; k < 4; k++)       // v45: wheel speeds x100; FAKEBOX.whl = [4 mph] or null, .fwOld = packet before v45
      i16(FB.whl !== undefined ? FB.whl && FB.whl[k] : L.mph * (1 + (k & 1 ? -0.02 : 0.02) * Math.sin(performance.now() / 1500)), 100);
    return new Uint8Array(b.buffer);
  }
  // fake shift log: when the simulated gear goes up, make a shift shaped like the captured 1-2
  FB.shiftN = 0;
  let lastG = 0;
  function fakeShift(L) {
    const g = L.gear;
    if (g > lastG && lastG > 0 && L.mph > 5) {
      const r0 = 6520 - lastG * 120, dur = 1300 - lastG * 120, k = [240, 122, 76, 56, 45], mph = L.mph;
      const t = [], rpm = [], ped = [], tps = [], sp = [];
      for (let ms = -500; ms <= dur + 500; ms += 20) {
        let r, p, th;
        if (ms < -120) { r = r0 - (-120 - ms) * 1.2; p = 100; th = 31; }
        else if (ms < 0) { r = r0; p = 100 * (-ms / 120); th = 17 + 14 * (-ms / 120); }
        else if (ms <= dur - 200) { r = r0 - 1.5 * ms; p = 0; th = 16 + 2 * Math.sin(ms / 90); }
        else if (ms <= dur) { const m = mph * k[g - 1], f = (ms - (dur - 200)) / 200; r = (r0 - 1.5 * (dur - 200)) * (1 - f) + m * f; p = 0; th = 16; }
        else { r = mph * k[g - 1] + (ms - dur) * 0.4; p = Math.min(80, (ms - dur) * 0.25); th = 12 + p * 0.5; }
        t.push(ms); rpm.push(Math.round(r)); ped.push(+p.toFixed(1)); tps.push(+th.toFixed(1)); sp.push(+mph.toFixed(1));
      }
      FB.shiftN++;
      FB.shift = { n: FB.shiftN, from: lastG, to: g, clock: new Date().toISOString().slice(0, 19).replace('T', ' '),
        dur: dur / 1000, drop: 1500, peak: 17.9, in: 0, out: dur, t, rpm, ped, tps, mph: sp, brk: t.map(() => 0), brake: 0, ht: 0 };
    }
    FB.clutch = false;
    lastG = g;
  }
  // fake drive summaries: a live one growing with the sim, plus three past drives
  const fd = { t0: Math.floor(Date.now() / 1000), mi: 0, top: 0, rpm: 0, gs: [0, 0, 0, 0, 0], gf: 0, gb: 0, gl: 0, last: performance.now() };
  function fakeDrives() {
    const L = FB.L || {}, now = performance.now(), dt = (now - fd.last) / 1000; fd.last = now;
    fd.mi += (L.mph || 0) * dt / 3600; fd.top = Math.max(fd.top, L.mph || 0); fd.rpm = Math.max(fd.rpm, L.rpm || 0);
    if (L.gear > 0) fd.gs[L.gear - 1] += dt;
    fd.gf = Math.max(fd.gf, (L.lon || 0) * 1000); fd.gb = Math.min(fd.gb, (L.lon || 0) * 1000); fd.gl = Math.max(fd.gl, Math.abs(L.lat || 0) * 1000);
    const d = Math.floor(Date.now() / 1000) - fd.t0;
    const cur = { t: fd.t0, d, m: Math.round(d * 0.8), i: Math.round(d * 0.2), mi: fd.mi, top: fd.top, rpm: Math.round(fd.rpm),
      gs: fd.gs.map(Math.round), sh: FB.shiftN, em: 196, ea: 190, im: 78, ia: 74, gf: Math.round(fd.gf), gb: Math.round(fd.gb), gl: Math.round(fd.gl),
      hs: 0, pm: 100, wot: 12, ca: FB.shiftN ? 1080 : 0, cb: 820, cw: 1300, dr: 1500, ht: 0,
      gal: fd.mi / 31, mpg: fd.mi > 0.3 ? 31 : 0, oat: 41, cn: 4, us: 28, os: 0, un: 1, on: 0 };
    const past = (h, mi, d, top) => ({ t: fd.t0 - h * 3600, d, m: Math.round(d * 0.85), i: Math.round(d * 0.15), mi, top, rpm: 5200 + h * 40,
      gs: [40, 160, 420, 520, Math.round(d * 0.3)], sh: 38 + h, em: 201, ea: 194, im: 81, ia: 70, gf: 280, gb: -460, gl: 380, hs: 1,
      pm: 100, wot: 9, ca: 1120, cb: 760, cw: 1680, dr: 1460, ht: 2,
      ...(h < 50 ? { gal: mi / 32.6, mpg: 32.6, oat: 34, cn: 22, us: 41, os: 27, un: 3, on: 1 } : { gal: 0, mpg: 0, oat: -32768, cn: 0, us: 0, os: 0, un: 0, on: 0 }) });
    return { n: 3, cur, list: [past(3, 14.2, 1520, 63), past(26, 31.7, 2810, 74), past(50, 6.3, 840, 48)],
      last: 'Kept: 14.2 mi, 25 min. Ended by the hand brake.', mode: 'hb', hb: 0 };
  }
  let tL = 0, tP = 0, tI = 0;
  async function loop() {
    const now = performance.now();
    while (FB.reqs.length) {
      const r = FB.reqs.shift(), sp = r.indexOf(' '), id = r.slice(0, sp), rest = r.slice(sp + 1);
      const path = rest.split('?')[0], q = rest.includes('?') ? rest.slice(rest.indexOf('?') + 1) : '';
      FB.log.push(path + (q ? '?' + q : ''));
      let code = 200, body = '{}';
      if (path === '/time') body = 'ok';
      else if (path === '/shift') body = JSON.stringify(FB.shift || { n: 0 });
      else if (path === '/drives') body = JSON.stringify(fakeDrives());
      else if (path === '/get') {                   // v28 Bluetooth download: stream kind-5 chunks
        const qq = new URLSearchParams(q);
        if (qq.has('stop')) { FB.dl = null; body = 'ok'; }
        else {
          const f = LOGS.files.find(x => x.n === qq.get('f'));
          if (!f) { code = 404; body = 'Not found'; }
          else {
            const size = Math.min(f.s, FB.dlMax || 300000), off = Math.min(+qq.get('off') || 0, size);
            FB.dl = { size, off }; body = JSON.stringify({ f: f.n, size, off });
          }
        }
      }
      else if (path === '/files') {                 // box restarts into WiFi Files mode, Bluetooth off
        body = 'ok';
        setTimeout(() => { FB.files = true; FB.powerOff(); }, 1200);
        setTimeout(() => { FB.files = false; FB.powerOn(); }, FB.filesMs || 600000);
      }
      else {
        const res = await fakeApi(rest, path === '/save' ? { body: q } : {});
        code = res.ok ? 200 : 409;
        body = typeof res._o === 'string' ? res._o : JSON.stringify(res._o);
      }
      queue(3, new TextEncoder().encode(`${id} ${code} ${body}`), false);
    }
    if (ready()) {
      while (FB.dl && !FB.dlPause && FB.q.filter(m => m.kind === 5).length < 2 && FB.q.length < 6) {
        const n = Math.min(2048, FB.dl.size - FB.dl.off);
        if (n <= 0) { FB.dl = null; break; }
        const c = new Uint8Array(4 + n);
        new DataView(c.buffer).setUint32(0, FB.dl.off, true);
        for (let i = 0; i < n; i++) c[4 + i] = ((FB.dl.off + i) * 31) & 255;   // checkable pattern
        queue(5, c, false); FB.dl.off += n;
      }
      if (now - tL >= 50) { tL = now; const L = sim(); FB.L = L; fakeShift(L); queue(1, live(L), true); }
      if (now - tP >= (FB.mtu >= 100 ? 100 : 250)) {
        tP = now; const hex = (FB.L || sim()).px, a = new Uint8Array(hex.length / 2);
        for (let i = 0; i < a.length; i++) a[i] = parseInt(hex.substr(i * 2, 2), 16);
        queue(2, a, true);
      }
      if (now - tI >= 1000) {
        tI = now; const L = FB.L || sim();
        queue(4, new TextEncoder().encode(JSON.stringify({ log: L.log, mode: 'Bluetooth', ssid: 'ESP-OBD', ip: '192.168.4.1', host: 'esp-obd.local', cli: 0, fw: window.FAKEBOX?.fw || FW, mtu: FB.mtu, files: 1, bt: [3, 0, 4900, 180], tank: FB.tank, econ: FB.econ, bal: FB.balI, bat: FB.bat, pids: FB.pids, tp: FB.tp })), true);
      }
    }
    sendSome();
    setTimeout(loop, 10);
  }
  loop();
})();

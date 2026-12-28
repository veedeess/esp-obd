// Layout + Bluetooth files: status line never cut off, 4 tabs, Setup groups in the user's order with closed
// sub-groups (one open at a time, values on the headings, rows that don't apply hidden, note for an old box),
// "?" explainers, Bluetooth file list/download (with a stall + resume)/delete, Drives "last drive" line.
// Screenshots: layout_header.png, setup_closed.png, setup_<group>[_<sub-group>].png, layout_files.png
const { chromium } = require('playwright'); const fs = require('fs');
const fake = fs.readFileSync(__dirname + '/fakebox.js', 'utf8');
const OUT = process.env.OUT || '/tmp';
let bad = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) bad++; };
(async () => {
  const br = await chromium.launch();
  const ctx = await br.newContext({ viewport: { width: 360, height: 760 }, deviceScaleFactor: 2, acceptDownloads: true });
  await ctx.addInitScript(fake);
  const p = await ctx.newPage(); const errs = []; p.on('pageerror', e => errs.push(e.message));
  p.on('dialog', d => d.accept());
  await p.goto('http://localhost:8765/index.html'); await p.waitForTimeout(400);
  // status line: whole text visible (not clipped), on its own line under the buttons
  await p.evaluate(() => { BT.dev = {}; BT.err = 'NetworkError: Bluetooth Device is no longer in range'; });
  await p.waitForTimeout(200);
  const st = await p.$eval('#stat', e => ({ sw: e.scrollWidth, cw: e.clientWidth, top: e.getBoundingClientRect().top,
    btn: document.querySelector('#btBtn').getBoundingClientRect().bottom, txt: e.textContent }));
  ok(st.sw <= st.cw + 1 && st.top >= st.btn - 1, `status line fits on its own line: "${st.txt}"`);
  await p.screenshot({ path: `${OUT}/layout_header.png`, clip: { x: 0, y: 0, width: 360, height: 140 } });
  await p.evaluate(() => { BT.dev = null; BT.err = ''; });
  ok(await p.$$eval('nav button', b => b.map(x => x.textContent.trim()).join('|')) === 'Gauges|G-meter|Drives|Setup', 'four tabs');
  await p.click('#btBtn');
  await p.waitForFunction(() => BT.state === 'on' && Date.now() - lastMsg < 1500, null, { timeout: 30000 });
  // Setup order
  await p.click('nav button[data-tab=setup]');
  const heads = sel => p.$$eval(sel + ' > summary .st', s => s.map(x => { const c = x.cloneNode(true); c.querySelectorAll('.badge').forEach(b => b.remove()); return c.textContent.trim(); }).join('|'));
  const order = await heads('#tab-setup > details.sec');
  ok(order === 'Recording|Files & firmware|Car connection|Gauge look & shift light|Car setup|Check engine & modules|Bench & system', 'Setup order: ' + order);
  const sub = { files: 'Firmware update (WiFi)', car: 'Bus & self-test|Live CAN IDs', look: 'Shift point & range|Tach & gear dots|Brightness|Upshift reminder',
    carsetup: 'Gears|Tires|Motion sensor|Fuel', codes: 'Other modules', bench: 'System info' };
  for (const [k, v] of Object.entries(sub)) ok(await heads(`details[data-sec=${k}] > details.grp`) === v, `sub-groups of ${k}: ${v}`);
  ok(await p.evaluate(() => !document.querySelector('#tab-setup details[open]')), 'everything starts closed');
  await p.waitForTimeout(700);
  await p.screenshot({ path: `${OUT}/setup_closed.png` });
  // a tap opens one group and closes the one beside it; the heading stays under the finger
  const tap = async sel => { await p.click(`details[${sel}] > summary .st`); await p.waitForTimeout(150); };
  await tap('data-sec=look'); await tap('data-grp=bright');
  const y0 = await p.$eval('details[data-grp=up] > summary', e => { e.scrollIntoView({ block: 'center' }); return e.getBoundingClientRect().top; });
  await tap('data-grp=up');
  const y1 = await p.$eval('details[data-grp=up] > summary', e => e.getBoundingClientRect().top);
  ok(await p.$$eval('#tab-setup details[open]', d => d.map(x => x.dataset.sec || x.dataset.grp).join()) === 'look,up', 'one sub-group open at a time');
  const maxed = await p.evaluate(() => scrollY < 1);
  ok(Math.abs(y1 - y0) < 2 || maxed, `tapped heading stays put (${y0.toFixed(0)} -> ${y1.toFixed(0)})`);
  // values on the headings
  const sv = k => p.$eval(`[data-sv=${k}]`, e => e.textContent);
  ok(await sv('up') === '2200 rpm, 20 s' && await sv('range') === '6200 rpm' && await sv('bright') === '40 / 6, sunset', `values on the headings: ${await sv('up')} | ${await sv('range')} | ${await sv('bright')}`);
  // rows that only matter with another setting
  const vis = k => p.$eval(`[data-k=${k}]`, e => !e.closest('.row').hidden);
  ok(await vis('upRpm'), 'reminder details shown while it is on');
  await p.click('[data-k=upOn]'); await p.waitForTimeout(400);
  ok(!await vis('upRpm') && !await vis('upPedal') && await sv('up') === 'off', 'and hidden when it is off');
  await p.click('[data-k=upOn]'); await p.waitForTimeout(400);
  await tap('data-grp=dots');
  ok(!await vis('tachCol'), 'color pickers hidden with per-gear colors');
  await p.selectOption('[data-k=colors]', '1'); await p.waitForTimeout(400);
  ok(await vis('tachCol') && await vis('gearCol'), 'color pickers shown with your own colors');
  await p.selectOption('[data-k=colors]', '0'); await p.waitForTimeout(300);
  // the box is only asked for the ID list while that list is open
  await tap('data-sec=car');
  await p.evaluate(() => { FAKEBOX.log.length = 0; }); await p.waitForTimeout(1300);
  ok(await p.evaluate(() => !FAKEBOX.log.some(x => x.startsWith('/canids'))), 'Car connection alone asks for nothing');
  await tap('data-grp=bus'); await p.waitForTimeout(1300);
  ok(await p.evaluate(() => FAKEBOX.log.filter(x => x.startsWith('/canids')).every(x => x === '/canids?sum=1')) && /0 bus errors/.test(await p.$eval('#busHealth', e => e.textContent)), 'Bus & self-test asks for the short reply');
  await tap('data-grp=ids'); await p.waitForTimeout(1300);
  ok(await p.$$eval('#ids .idrow', r => r.length) === 24 && await sv('ids') === '24 IDs', 'Live CAN IDs lists them');
  await tap('data-grp=ids'); await tap('data-sec=car');
  // older box firmware: one note, and settings it doesn't have are hidden
  await p.evaluate(() => { FAKEBOX.fw = '2026-12-10 v35'; }); await p.waitForTimeout(1700);
  ok(/firmware v35; this page was made for v\d+/.test(await p.$eval('#fwNote', e => e.hidden ? '' : e.textContent)), 'note for an older box: ' + await p.$eval('#fwNote', e => e.textContent));
  await p.evaluate(() => { const { upOn, upRpm, upSec, upPedal, upPedalMin, upMph, upHz, ...old } = C; C = old; fillCfg(); });
  ok(!await vis('upOn') && !await vis('upRpm') && await vis('shift'), 'settings the box lacks are hidden');
  await p.evaluate(async () => { FAKEBOX.fw = undefined; C = await (await fetch('/cfg')).json(); fillCfg(); }); await p.waitForTimeout(1700);
  ok(await p.$eval('#fwNote', e => e.hidden) && await vis('upOn'), 'note gone with current firmware');
  // ? buttons: explainers hidden, open in place, every ? points at something
  ok(await p.evaluate(() => [...document.querySelectorAll('.qbtn')].every(b => document.getElementById(b.dataset.q))), 'every ? has its explainer');
  ok(await p.evaluate(() => [...document.querySelectorAll('.help')].every(h => h.hidden)), 'explainers start hidden');
  await p.evaluate(() => { document.querySelector('details[data-sec=car]').open = true; });
  await p.waitForTimeout(200);
  const tx = await p.evaluate(() => $('#canTx').checked);
  await p.click('[data-q=hTx]');
  ok(await p.evaluate(() => !$('#hTx').hidden && $('[data-q=hTx]').getAttribute('aria-expanded') === 'true'), '? opens its explainer');
  ok(await p.evaluate(() => $('#canTx').checked) === tx, '? inside a row does not flip its checkbox');
  await p.click('[data-q=hTx]');
  ok(await p.evaluate(() => $('#hTx').hidden), '? closes it again');
  await p.evaluate(() => { document.querySelector('details[data-sec=car]').open = false; });
  // files over Bluetooth
  await p.evaluate(() => { document.querySelector('details[data-sec=files]').open = true; });
  await p.waitForFunction(() => document.querySelectorAll('#fileList .frow').length > 0, null, { timeout: 5000 });
  ok(/files?, \d+ of \d+ MB used/.test(await p.$eval('#fileInfo', e => e.textContent)), 'file list: ' + await p.$eval('#fileInfo', e => e.textContent));
  await p.evaluate(() => { FAKEBOX.dlMax = 200000; });
  const name = await p.$eval('#fileList button[data-dl]', b => b.dataset.dl);
  const dlP = p.waitForEvent('download', { timeout: 30000 });
  await p.click(`#fileList button[data-dl="${name}"]`);
  await p.waitForFunction(() => DL.got > 30000, null, { timeout: 10000 });
  await p.evaluate(() => { FAKEBOX.dlPause = true; FAKEBOX.dl = null; });   // link stalls mid-file
  await p.screenshot({ path: `${OUT}/layout_files.png`, fullPage: true });
  await p.waitForTimeout(800);
  await p.evaluate(() => { FAKEBOX.dlPause = false; });
  const dl = await dlP;
  const buf = fs.readFileSync(await dl.path());
  let good = buf.length === 200000;
  for (let i = 0; good && i < buf.length; i++) if (buf[i] !== ((i * 31) & 255)) good = false;
  ok(good && dl.suggestedFilename() === name, `download resumed after a stall and saved intact: ${name}, ${buf.length} bytes`);
  ok(await p.evaluate(() => FAKEBOX.log.some(x => /^\/get\?f=.*&off=\d+/.test(x) && !/off=0$/.test(x))), 'asked to resume from where it got to');
  ok(/Saved .* to Downloads/.test(await p.$eval('#dlInfo', e => e.textContent)), await p.$eval('#dlInfo', e => e.textContent));
  await p.evaluate(() => { for (let i = 0; i < 9; i++) FAKEBOX.logs.files.push({ n: `rec_2026-10-0${i + 1}_1200.rec`, s: 5e6, t: 1759320000 + i * 86400 }); });
  await p.click('#fileRefresh'); await p.waitForTimeout(500);
  ok(await p.$$eval('#fileList .frow', r => r.length) === 5 && await p.$eval('#fileMore', b => b.textContent) === 'Show all 12 files' && await sv('files') === '12 files', 'long file list: newest 5 first');
  await p.click('#fileMore'); await p.waitForTimeout(200);
  const n0 = await p.$$eval('#fileList .frow', r => r.length);
  ok(n0 === 12, 'Show all shows them');
  await p.click('#fileList button[data-del]'); await p.waitForTimeout(400);
  ok(await p.$$eval('#fileList .frow', r => r.length) === n0 - 1, 'delete removes it from the list');
  // WiFi button
  ok(await p.$eval('#filesBtn', b => b.textContent) === 'Switch box to WiFi', 'WiFi button while connected');
  // drives: how the last drive ended
  await p.click('nav button[data-tab=trips]');
  await p.waitForFunction(() => !$('#trLast').hidden, null, { timeout: 5000 }).catch(() => {});
  ok(/Last drive: Kept/.test(await p.$eval('#trLast', e => e.textContent)), 'Drives shows how the last drive ended');
  await p.click('nav button[data-tab=setup]');
  await p.evaluate(() => { document.querySelector('details[data-sec=bench]').open = document.querySelector('details[data-grp=sys]').open = true; });
  await p.waitForTimeout(1300);
  ok(/busy 3, dropped 0, last big reply 4\.8 KB in 180 ms/.test(await p.$eval('#sys', e => e.textContent)), 'Bench shows the Bluetooth sending counters');
  for (const [k, gs] of [['rec', []], ['files', ['fw']], ['car', ['bus', 'ids']], ['look', ['range', 'dots', 'bright', 'up']], ['carsetup', ['gears', 'tires', 'imu', 'fuel']], ['codes', ['mods']], ['bench', ['sys']]])
    for (const g of ['', ...gs]) {
      await p.evaluate(([k, g]) => { document.querySelectorAll('#tab-setup details').forEach(d => { d.open = d.dataset.sec === k || (!!g && d.dataset.grp === g); }); window.scrollTo(0, 0); }, [k, g]);
      await p.waitForTimeout(1200);
      await p.screenshot({ path: `${OUT}/setup_${k}${g ? '_' + g : ''}.png`, fullPage: true });
    }
  ok(!errs.length, 'no page errors' + (errs.length ? ': ' + errs.join(' | ') : ''));
  if (bad) process.exitCode = 1;
  await br.close();
})();

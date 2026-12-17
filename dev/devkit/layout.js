// Page v21 layout + Bluetooth files: status line never cut off, 4 tabs, Setup groups in the user's order,
// "?" explainers, Bluetooth file list/download (with a stall + resume)/delete, Drives "last drive" line.
// Screenshots: layout_header.png, layout_setup.png, layout_files.png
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
  const order = await p.$$eval('#tab-setup > details.sec > summary', s => s.map(x => { const c = x.cloneNode(true); c.querySelectorAll('.badge').forEach(b => b.remove()); return c.textContent.trim(); }).join('|'));
  ok(order === 'Recording|Files & firmware|Car connection|Gauge look & shift light|Car setup|Check engine & modules|Bench & system', 'Setup order: ' + order);
  ok(await p.$$eval('#tab-setup details[data-sec=look] h3.sub', h => h.map(x => x.textContent.replace('?', '').trim()).join('|')) === 'Gauge look|Shift light|Upshift reminder', 'look + shift light nested');
  ok(await p.$$eval('#tab-setup details[data-sec=carsetup] h3.sub', h => h.map(x => x.textContent.replace('?', '').trim()).join('|')) === 'Gears|Motion sensor|Traction control|Fuel', 'car setup nested');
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
  const n0 = await p.$$eval('#fileList .frow', r => r.length);
  await p.click('#fileList button[data-del]'); await p.waitForTimeout(400);
  ok(await p.$$eval('#fileList .frow', r => r.length) === n0 - 1, 'delete removes it from the list');
  // WiFi button
  ok(await p.$eval('#filesBtn', b => b.textContent) === 'Switch box to WiFi', 'WiFi button while connected');
  // drives: how the last drive ended
  await p.click('nav button[data-tab=trips]');
  await p.waitForFunction(() => !$('#trLast').hidden, null, { timeout: 5000 }).catch(() => {});
  ok(/Last drive: Kept/.test(await p.$eval('#trLast', e => e.textContent)), 'Drives shows how the last drive ended');
  await p.click('nav button[data-tab=setup]');
  await p.evaluate(() => { document.querySelector('details[data-sec=bench]').open = true; });
  await p.waitForTimeout(1300);
  ok(/busy 3, dropped 0, last big reply 4\.8 KB in 180 ms/.test(await p.$eval('#sys', e => e.textContent)), 'Bench shows the Bluetooth sending counters');
  await p.click('nav button[data-tab=setup]');
  await p.evaluate(() => { document.querySelectorAll('#tab-setup details.sec').forEach(d => { d.open = d.dataset.sec !== 'codes'; }); window.scrollTo(0, 0); });
  await p.waitForTimeout(500);
  await p.screenshot({ path: `${OUT}/layout_setup.png`, fullPage: true });
  ok(!errs.length, 'no page errors' + (errs.length ? ': ' + errs.join(' | ') : ''));
  if (bad) process.exitCode = 1;
  await br.close();
})();

// Page v30 (firmware v40): volts without Transmit, LOW VOLTS on every look, volts at the last start in System info.
// Screenshots: volts_lcd.png, volts_analog.png, volts_vfd.png
const { chromium } = require('playwright'); const fs = require('fs');
const fake = fs.readFileSync(__dirname + '/fakebox.js', 'utf8');
const OUT = process.env.OUT || '/tmp';
let bad = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) bad++; };
(async () => {
  const br = await chromium.launch();
  const ctx = await br.newContext({ viewport: { width: 360, height: 780 }, deviceScaleFactor: 2 });
  await ctx.addInitScript(fake);
  const p = await ctx.newPage(); const errs = []; p.on('pageerror', e => errs.push(e.message));
  await p.goto('http://localhost:8765/index.html'); await p.waitForTimeout(400);
  await p.evaluate(() => setTheme('lcd'));
  await p.click('#btBtn');
  await p.waitForFunction(() => BT.state === 'on' && D.volt != null && D.lo != null, null, { timeout: 30000 });
  ok(await p.evaluate(() => !!D.lo && D.volt > 14 && D.adv === null), 'volts shown in listen-only, advance not');
  await p.waitForTimeout(700);
  ok(/^Listen-only: ignition advance needs Transmit/.test(await p.$eval('#txHint', e => e.hidden ? '' : e.textContent)), 'hint names advance only');
  ok(await p.evaluate(() => D.vlow === 0), 'no warning at normal volts');
  await p.evaluate(() => { FAKEBOX.volt = 12.1; FAKEBOX.vlow = 1; }); await p.waitForTimeout(300);
  ok(await p.evaluate(() => D.vlow === 1 && D.volt === 12.1), 'not charging');
  ok(await p.evaluate(() => /Not charging: 12\.1 V with the engine running/.test(document.body.textContent)), 'said once');
  for (const t of ['lcd', 'analog', 'vfd']) {
    await p.evaluate(t => setTheme(t), t); await p.waitForTimeout(1100);
    await p.screenshot({ path: `${OUT}/volts_${t}.png` });
  }
  await p.click('nav button[data-tab=setup]');
  await p.evaluate(() => { document.querySelector('details[data-sec=bench]').open = document.querySelector('details[data-grp=sys]').open = true; });
  await p.waitForTimeout(1300);
  let t = await p.$eval('#sys', e => e.textContent);
  ok(/Battery12\.1 V, not charging/.test(t) && /Last engine start12\.3 V before, lowest 9\.8 V cranking/.test(t), 'system info: battery and last start');
  await p.evaluate(() => { FAKEBOX.vlow = 0; FAKEBOX.volt = 14.4; FAKEBOX.bat = [-1, -1]; }); await p.waitForTimeout(1300);
  t = await p.$eval('#sys', e => e.textContent);
  ok(/Battery14\.4 V, engine/.test(t) && /Last engine startnot seen/.test(t), 'start not seen');
  await p.evaluate(() => { FAKEBOX.bat = [12.2, -1]; FAKEBOX.volt = null; }); await p.waitForTimeout(1300);
  t = await p.$eval('#sys', e => e.textContent);
  ok(/Batteryno reading/.test(t) && /12\.2 V before, cranking not seen/.test(t), 'frame missing');
  ok(await p.evaluate(() => { setTheme('lcd'); return NEEDS_TX.has('volt') && D.volt === null; }), 'falls back to NEEDS TX without it');
  ok(!errs.length, 'no page errors ' + errs.join(' | '));
  await br.close(); console.log(bad ? `${bad} FAILED` : 'ALL PASSED'); process.exit(bad ? 1 : 0);
})();

// Page v26 upshift reminder (firmware v36): live flag -> UPSHIFT on all three looks, settings saved.
// Screenshots: up_lcd.png, up_analog.png, up_vfd.png, up_setup.png
const { chromium } = require('playwright'); const fs = require('fs');
const fake = fs.readFileSync(__dirname + '/fakebox.js', 'utf8');
const OUT = process.env.OUT || '/tmp';
let bad = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) bad++; };
(async () => {
  const br = await chromium.launch();
  const ctx = await br.newContext({ viewport: { width: 360, height: 900 }, deviceScaleFactor: 2 });
  await ctx.addInitScript(fake);
  const p = await ctx.newPage(); const errs = []; p.on('pageerror', e => errs.push(e.message));
  await p.goto('http://localhost:8765/index.html'); await p.waitForTimeout(400);
  await p.evaluate(() => setTheme('lcd'));
  await p.click('#btBtn');
  await p.waitForFunction(() => BT.state === 'on' && Date.now() - lastMsg < 1500, null, { timeout: 30000 });
  ok(await p.evaluate(() => D.up === 0), 'no reminder by default');
  await p.evaluate(() => { FAKEBOX.up = 1; });
  await p.waitForFunction(() => D.up === 1, null, { timeout: 3000 }).catch(() => {});
  ok(await p.evaluate(() => D.up === 1), 'reminder flag decoded');
  // blink: catch an "on" half of the cycle for the screenshots
  const onPhase = () => p.waitForFunction(() => upBlinkOn(), null, { timeout: 2000 });
  await onPhase(); await p.waitForTimeout(60);
  await p.screenshot({ path: `${OUT}/up_lcd.png`, clip: { x: 0, y: 0, width: 360, height: 420 } });
  for (const t of ['analog', 'vfd']) {
    await p.evaluate(t => setTheme(t), t); await p.waitForTimeout(1000);
    await onPhase(); await p.waitForTimeout(60);
    await p.screenshot({ path: `${OUT}/up_${t}.png` });
  }
  await p.evaluate(() => setTheme('lcd'));
  await p.evaluate(() => { FAKEBOX.up = 0; });

  // settings: filled from /cfg, a change posts /save
  await p.click('nav button[data-tab=setup]');
  await p.evaluate(() => { document.querySelector('details[data-sec=look]').open = document.querySelector('details[data-grp=up]').open = true; });
  await p.waitForTimeout(500);
  const v = await p.evaluate(() => ['upOn', 'upRpm', 'upSec', 'upPedalMin', 'upPedal', 'upMph', 'upHz'].map(k => {
    const e = document.querySelector(`[data-k=${k}]`); return e.type === 'checkbox' ? e.checked : e.value; }));
  ok(JSON.stringify(v) === JSON.stringify([true, '2200', '20', '5', '30', '5', '2']), 'settings filled: ' + JSON.stringify(v));
  await p.$eval('[data-k=upRpm]', e => e.scrollIntoView());
  await p.fill('[data-k=upRpm]', '2300'); await p.$eval('[data-k=upRpm]', e => e.dispatchEvent(new Event('change')));
  await p.waitForTimeout(600);
  ok(await p.evaluate(() => C.upRpm === 2300), 'upRpm change saved (box answered with it)');
  await p.screenshot({ path: `${OUT}/up_setup.png` });
  ok(errs.length === 0, 'no page errors ' + errs.join(' | '));
  await br.close();
  console.log(bad ? `${bad} FAILED` : 'ALL PASSED'); process.exit(bad ? 1 : 0);
})();

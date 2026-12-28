// Page v33 (firmware v44): tire size setting, speed correction, low tire warning on every look and in Setup.
// Screenshots: tires_lcd.png, tires_analog.png, tires_vfd.png, tires_setup.png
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
  await p.waitForFunction(() => BT.state === 'on' && D.tp && C.tireSel != null, null, { timeout: 30000 });
  const status = () => p.evaluate(() => statusLine()), tpTxt = () => p.$eval('#tpTxt', e => e.textContent);
  ok(!/LOW TIRE/.test(await status()) && await p.evaluate(() => D.tire === 0), 'no warning normally');
  await p.evaluate(() => { FAKEBOX.tp = [2, 15, 15, 2, 1, -0.31, 0.02]; });
  await p.waitForFunction(() => D.tire === 1 && D.tp[3] === 2);
  await p.waitForTimeout(200);
  ok(/LOW TIRE FR</.test(await status()), 'status line names the wheel');
  ok(await p.evaluate(() => /Low tire\? Check the front right$/.test(document.querySelector('#toast').textContent)), 'said once, with the name');
  for (const t of ['analog', 'vfd', 'lcd']) {
    await p.evaluate(t => setTheme(t), t); await p.waitForTimeout(1100);
    if (t === 'lcd') await p.waitForFunction(() => D.tc !== 0 || Date.now() % 4000 < 500);
    await p.screenshot({ path: `${OUT}/tires_${t}.png` });
  }
  await p.click('nav button[data-tab=setup]');
  await p.evaluate(() => { document.querySelector('details[data-sec=carsetup]').open = document.querySelector('details[data-grp=tires]').open = true; });
  await p.waitForTimeout(1300);
  ok(await tpTxt() === 'LOW TIRE: check the front right. Against what it learned: front right 0.31% faster, rear left 0.02% faster.', 'Setup text: ' + await tpTxt());
  ok(await p.$eval('[data-sv=tires]', e => e.textContent) === 'LOW TIRE, 195/60R15', 'heading shows size and warning');
  const vis = k => p.$eval(`[data-k=${k}]`, e => e.offsetParent !== null);
  ok(await vis('tireAdj1') && !await vis('tireAdj0') && await p.$eval('[data-k=tireAdj1]', e => +e.value === 2), 'correction for the size on the car');
  await p.screenshot({ path: `${OUT}/tires_setup.png`, fullPage: true });
  // learning a gear undoes the correction: rpm per mph as the car counts it
  ok(Math.abs(await p.evaluate(() => spdK()) - 1.02) < 1e-9, 'correction factor');
  await p.selectOption('[data-k=tireSel]', '0'); await p.waitForTimeout(1400);
  ok(await vis('tireAdj0') && !await vis('tireAdj1') && await p.evaluate(() => spdK() === 1), 'other size, its own correction');
  ok(/^Not watching yet/.test(await tpTxt()), 'changing the size forgets the old tires');
  await p.click('#tpBtn'); await p.waitForTimeout(200);
  ok(await p.evaluate(() => FAKEBOX.tp[0] === 0) && await p.$eval('#tpBtn', e => e.textContent) === 'Tap again to confirm', 'first tap only arms');
  await p.click('#tpBtn'); await p.waitForTimeout(1400);
  ok(/^Learning these tires: 0%. Needs about 5 more min/.test(await tpTxt()), 'second tap starts learning');
  await p.evaluate(() => { FAKEBOX.tp = [1, 13, 15, 0, 0, 0, 0]; }); await p.waitForTimeout(1300);
  ok(/^Learning these tires: 87%. Needs about 1 more min/.test(await tpTxt()), 'progress');
  await p.evaluate(() => { FAKEBOX.tp = [2, 15, 15, 4, 0, 0, 0]; }); await p.waitForTimeout(1300);
  ok(/^LOW TIRE: check the rear left. From an earlier drive/.test(await tpTxt()), 'warning kept from the last drive');
  await p.uncheck('[data-k=tpOn]'); await p.waitForTimeout(700);
  ok(!await vis('tpLim') && await p.evaluate(() => D.tire === 0 && document.querySelector('#tpBtn').offsetParent === null), 'switched off: no warning, rows hidden');
  // a box before v44 has none of it
  await p.evaluate(() => { for (const k of ['tireSel', 'tireAdj0', 'tireAdj1', 'tpOn', 'tpLim']) delete C[k]; showRows(); });
  ok(!await vis('tireSel') && await p.evaluate(() => spdK() === 1), 'older box: settings hidden, no correction');
  ok(!errs.length, 'no page errors ' + errs.join(' | '));
  await br.close(); console.log(bad ? `${bad} FAILED` : 'ALL PASSED'); process.exit(bad ? 1 : 0);
})();

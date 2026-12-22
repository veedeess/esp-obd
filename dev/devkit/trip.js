// Page v29 (firmware v39): mpg now / this drive, outside temperature, understeer/oversteer balance, on every look,
// the G-meter tab, Drives and Setup. Screenshots: trip_lcd.png, trip_analog.png, trip_vfd.png, trip_g_<state>.png, trip_drives.png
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
  await p.waitForFunction(() => BT.state === 'on' && Date.now() - lastMsg < 1500, null, { timeout: 30000 });
  await p.waitForFunction(() => D.mph === 0 && D.gph != null, null, { timeout: 60000 });
  ok(await p.evaluate(() => D.mpg === null && idling() && Math.abs(D.gph - 0.2) < 0.01), 'standing still: idle use, no mpg');
  await p.screenshot({ path: `${OUT}/trip_idle.png` });
  await p.waitForFunction(() => D.mph > 30 && D.gph > 1, null, { timeout: 60000 });
  const v = await p.evaluate(() => ({ g: D.gph, m: D.mpg, d: D.dmpg, o: D.oat, s: D.mph / D.gph }));
  ok(Math.abs(v.m - v.s) < 0.6 && v.d === 31.4 && v.o === 41, 'live fields: ' + JSON.stringify(v));
  for (const t of ['lcd', 'analog', 'vfd']) {
    await p.evaluate(t => setTheme(t), t); await p.waitForTimeout(1000);
    await p.screenshot({ path: `${OUT}/trip_${t}.png`, fullPage: true });
  }
  ok(await p.evaluate(() => tripVals(true).map(x => x[0] + x[1]).join()) === 'MPGNOW,MPGDRIVE,OUT°F', 'trip strip labels');
  await p.evaluate(() => { FAKEBOX.oat = -7; }); await p.waitForTimeout(200);
  ok(await p.evaluate(() => D.oat === -7 && gaugeVals().oat === '-7' && tripVals(true)[2][2] === '-7'), 'below zero');
  await p.evaluate(() => { FAKEBOX.oat = 41; FAKEBOX.dmpg = null; }); await p.waitForTimeout(200);
  ok(await p.evaluate(() => D.dmpg === null && tripVals(true)[1][2] === null), 'drive too short: no figure');
  await p.evaluate(() => { FAKEBOX.dmpg = undefined; setTheme('lcd'); });

  // balance on the G-meter tab
  await p.click('nav button[data-tab=g]');
  const shot = n => p.screenshot({ path: `${OUT}/trip_g_${n}.png` });
  await p.evaluate(() => { FAKEBOX.bal = null; }); await p.waitForTimeout(300);
  ok(await p.evaluate(() => D.balp === null && D.balSt === 0), 'straight: no balance'); await shot('straight');
  await p.evaluate(() => { FAKEBOX.bal = 38; }); await p.waitForTimeout(300);
  ok(await p.evaluate(() => D.balp === 38 && D.balSt === 1 && balHold.st === 1 && balHold.pct === 38), 'understeer 38%'); await shot('under');
  await p.evaluate(() => { FAKEBOX.bal = -52; }); await p.waitForTimeout(300);
  ok(await p.evaluate(() => D.balp === -52 && D.balSt === 2 && balHold.st === 2 && balHold.pct === 52), 'oversteer 52%'); await shot('over');
  await p.evaluate(() => { FAKEBOX.bal = 6; }); await p.waitForTimeout(700);
  ok(await p.evaluate(() => D.balSt === 0 && balHold.st === 2 && Date.now() - balHold.t < 3000), 'the word stays a moment after'); await shot('held');
  await p.waitForTimeout(1100);
  ok(await p.$eval('#crnTxt', e => e.textContent) === 'Left, 0.46 g, 38 mph going in: understeer. Peaks: understeer 28%, oversteer 4%. ESC 0.1 s.', 'last corner: ' + await p.$eval('#crnTxt', e => e.textContent));
  await p.evaluate(() => { FAKEBOX.balI = [12, 0, 0, 0, 0, 0, 0]; }); await p.waitForTimeout(1300);
  ok(/^No corner yet.*still learning/.test(await p.$eval('#crnTxt', e => e.textContent)), 'before the first corner: ' + await p.$eval('#crnTxt', e => e.textContent));
  await p.evaluate(() => { FAKEBOX.bal = undefined; FAKEBOX.balI = [340, 3, -1, 0.31, 24, 0, 0, 12, 0, 0, 0]; }); await p.waitForTimeout(1300);
  ok(await p.$eval('#crnTxt', e => e.textContent) === 'Right, 0.31 g, 24 mph going in: no understeer or oversteer. Peaks: understeer 12%, oversteer 0%.', 'under the limit: peak still shown');

  // drives: new figures, and drives saved before v39 without them
  await p.click('nav button[data-tab=trips]');
  await p.waitForFunction(() => document.querySelectorAll('#trList details').length === 3, null, { timeout: 5000 });
  await p.evaluate(() => { document.querySelectorAll('#trList details').forEach(d => { d.open = true; }); });
  const t = await p.$$eval('#trList details', d => d.map(x => x.textContent));
  ok(/32\.6 mpg/.test(t[0]) && /Fuel used0\.44 gal/.test(t[0]) && /Outside34/.test(t[0]) && /Understeer3×, max 41%/.test(t[0]) && /Oversteer1×, max 27%/.test(t[0]), 'drive with fuel and corners');
  ok(!/mpg|Fuel used|Outside|Understeer/.test(t[2]) && /top 48 mph/.test(t[2]), 'older drive without them');
  await p.waitForTimeout(300); await p.screenshot({ path: `${OUT}/trip_drives.png`, fullPage: true });

  // setup
  await p.click('nav button[data-tab=setup]');
  await p.evaluate(() => { for (const s of ['[data-sec=carsetup]', '[data-grp=fuel]', '[data-sec=bench]', '[data-grp=sys]']) document.querySelector('details' + s).open = true; });
  await p.waitForTimeout(1300);
  ok(/fuel count, matched to 5 gal on the fuel gauge\./.test(await p.$eval('#tankTxt', e => e.textContent)), 'fuel text: ' + await p.$eval('#tankTxt', e => e.textContent));
  ok(/Outside temp41°F/.test(await p.$eval('#sys', e => e.textContent)) && /Steering learnedfrom 6 min of curves/.test(await p.$eval('#sys', e => e.textContent)), 'system info rows');
  ok(!errs.length, 'no page errors ' + errs.join(' | '));
  await br.close(); console.log(bad ? `${bad} FAILED` : 'ALL PASSED'); process.exit(bad ? 1 : 0);
})();

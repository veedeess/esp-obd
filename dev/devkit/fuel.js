// Page v24 fuel (firmware v32): fuel % on all three looks, gallons/mpg/range line, LOW FUEL word,
// Setup > Car setup > Fuel with the two-tap "I filled up".
// Screenshots: fuel_lcd.png, fuel_lcd_low.png, fuel_analog_low.png, fuel_vfd_low.png, fuel_setup.png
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
  await p.waitForFunction(() => BT.state === 'on' && Date.now() - lastMsg < 1500 && D.tank, null, { timeout: 30000 });
  await p.waitForTimeout(600);
  const d = await p.evaluate(() => ({ fuel: D.fuel, gal: D.fgal, low: D.flow, txt: $('#fuelTxt').textContent, vis: !$('#fuelBar').hidden }));
  ok(d.fuel === 59 && Math.abs(d.gal - 7.32) < 0.01 && d.low === 0, 'fuel decoded: ' + JSON.stringify(d));
  ok(d.vis && d.txt === 'Fuel 7.3 gal · 31.2 mpg this tank · ~228 mi left', 'fuel line: ' + d.txt);
  await p.screenshot({ path: `${OUT}/fuel_lcd.png` });

  await p.evaluate(() => { FAKEBOX.fuel = { pct: 12 }; });
  await p.waitForFunction(() => D.flow === 1, null, { timeout: 3000 }).catch(() => {});
  ok(await p.evaluate(() => D.flow === 1 && /^LOW FUEL · /.test($('#fuelTxt').textContent)), 'low fuel: ' + await p.$eval('#fuelTxt', e => e.textContent));
  await p.waitForTimeout(300);
  await p.screenshot({ path: `${OUT}/fuel_lcd_low.png` });
  for (const t of ['analog', 'vfd']) {
    await p.evaluate(t => setTheme(t), t); await p.waitForTimeout(1200);
    await p.screenshot({ path: `${OUT}/fuel_${t}_low.png` });
  }
  await p.evaluate(() => setTheme('lcd'));

  // last tank's mpg stands in until this tank has enough
  await p.evaluate(() => { FAKEBOX.tank = [8.4, 0.29, 0, 30.5, 45]; });
  await p.waitForTimeout(1300);
  ok(/ · 30\.5 mpg last tank · ~45 mi left$/.test(await p.$eval('#fuelTxt', e => e.textContent)), 'last tank mpg: ' + await p.$eval('#fuelTxt', e => e.textContent));
  await p.evaluate(() => { FAKEBOX.tank = [154.2, 4.94, 31.2, 30.5, 228]; FAKEBOX.fuel = { pct: 59 }; });

  // Setup > Car setup > Fuel
  await p.click('nav button[data-tab=setup]');
  await p.evaluate(() => { document.querySelector('details[data-sec=carsetup]').open = document.querySelector('details[data-grp=fuel]').open = true; });
  await p.waitForTimeout(1300);
  ok(/154\.2 mi, 4\.94 gal used\. This tank 31\.2 mpg\. Last tank 30\.5 mpg\. Range about 228 mi\./.test(await p.$eval('#tankTxt', e => e.textContent)), 'tank text: ' + await p.$eval('#tankTxt', e => e.textContent));
  await p.$eval('#fillBtn', b => b.scrollIntoView());
  await p.click('#fillBtn'); await p.waitForTimeout(200);
  ok(await p.$eval('#fillBtn', b => b.textContent) === 'Tap again to confirm' && !(await p.evaluate(() => FAKEBOX.log.some(x => /^\/tank\?fill/.test(x)))), 'first tap only arms it');
  await p.screenshot({ path: `${OUT}/fuel_setup.png` });
  await p.click('#fillBtn'); await p.waitForTimeout(1500);
  ok(await p.evaluate(() => FAKEBOX.log.some(x => /^\/tank\?fill=1/.test(x))), 'second tap sends /tank?fill=1');
  ok(/^Since the last fill-up: 0\.0 mi, 0\.00 gal used\. This tank: mpg after/.test(await p.$eval('#tankTxt', e => e.textContent)), 'new tank: ' + await p.$eval('#tankTxt', e => e.textContent));
  await p.click('#fillBtn'); await p.waitForTimeout(3400);
  ok(await p.$eval('#fillBtn', b => b.textContent) === 'I filled up', 'an armed button resets after 3 s');

  // no fuel reading (older firmware or key off): line hidden, gauge shows dashes
  await p.click('nav button[data-tab=gauges]');
  await p.evaluate(() => { FAKEBOX.fuel = null; }); await p.waitForTimeout(400);
  ok(await p.evaluate(() => D.fuel === null && $('#fuelBar').hidden), 'no reading: line hidden');
  ok(errs.length === 0, 'no page errors ' + errs.join(' | '));
  await br.close();
  console.log(bad ? `${bad} FAILED` : 'ALL PASSED'); process.exit(bad ? 1 : 0);
})();

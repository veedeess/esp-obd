// Page v34 (firmware v45): four live wheel speeds on the G-meter tab; no Demo checkbox in Setup.
// Screenshots: wheels.png, wheels_old.png
const { chromium } = require('playwright'); const fs = require('fs');
const fake = fs.readFileSync(__dirname + '/fakebox.js', 'utf8');
const OUT = process.env.OUT || '/tmp';
let bad = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) bad++; };
(async () => {
  const br = await chromium.launch();
  const ctx = await br.newContext({ viewport: { width: 360, height: 1000 }, deviceScaleFactor: 2 });
  await ctx.addInitScript(fake);
  const p = await ctx.newPage(); const errs = []; p.on('pageerror', e => errs.push(e.message));
  await p.goto('http://localhost:8765/index.html'); await p.waitForTimeout(400);
  // what each corner is asked to show, caught on its way to the digits
  await p.evaluate(() => { window.SHOWN = {}; const f = drawValue; drawValue = (p, b, s, a) => { SHOWN[b.key] = [s, b.x, b.y]; f(p, b, s, a); }; });
  await p.click('#btBtn');
  await p.waitForFunction(() => BT.state === 'on' && D.whl, null, { timeout: 30000 });
  await p.click('nav button[data-tab=g]');
  const shown = () => p.evaluate(() => [0, 1, 2, 3].map(i => SHOWN['whl' + i]?.[0]));
  await p.evaluate(() => { FAKEBOX.whl = [31.24, 33.5, 0, 102.96]; }); await p.waitForTimeout(700);
  ok(JSON.stringify(await shown()) === '["31.2","33.5","0.0","103.0"]', 'each wheel its own number: ' + await shown());
  ok(await p.evaluate(() => { const [a, b, c, d] = [0, 1, 2, 3].map(i => SHOWN['whl' + i]); return a[1] < b[1] && c[1] < d[1] && a[2] < c[2] && a[1] === c[1] && b[2] === a[2]; }), 'FL FR over RL RR');
  ok(await p.evaluate(() => { const b = gpanel.boxes; return b.every((x, i) => b.every((y, j) => i === j || x.x + x.w <= y.x || y.x + y.w <= x.x || x.y + x.h <= y.y || y.y + y.h <= x.y)); }), 'no tiles overlap');
  await p.evaluate(() => { FAKEBOX.whl = [62.1, 61.4, 62.0, 61.5]; }); await p.waitForTimeout(700);
  await p.screenshot({ path: `${OUT}/wheels.png` });
  await p.evaluate(() => { FAKEBOX.whl = null; }); await p.waitForTimeout(400);
  ok((await shown()).every(x => x == null) && await p.evaluate(() => !D.whlOld), 'no wheel speeds from the car: dashes');
  await p.evaluate(() => { FAKEBOX.fwOld = 1; }); await p.waitForTimeout(500);
  ok((await shown()).every(x => x == null) && await p.evaluate(() => D.whlOld === 1 && D.balp !== undefined), 'older box: dashes, says it needs v45');
  await p.screenshot({ path: `${OUT}/wheels_old.png` });
  await p.click('nav button[data-tab=setup]');
  await p.evaluate(() => { document.querySelector('details[data-sec=bench]').open = true; }); await p.waitForTimeout(300);
  ok(await p.evaluate(() => !document.querySelector('[data-k=demo]') && !/demo/i.test(document.querySelector('#tab-setup').textContent)), 'no Demo in Setup');
  await p.screenshot({ path: `${OUT}/wheels_setup.png` });
  ok(!errs.length, 'no page errors ' + errs.join(' | '));
  await br.close(); console.log(bad ? `${bad} FAILED` : 'ALL PASSED'); process.exit(bad ? 1 : 0);
})();

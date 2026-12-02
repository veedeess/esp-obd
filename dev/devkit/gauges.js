const { chromium } = require('playwright'); const fs = require('fs');
const fake = fs.readFileSync(__dirname + '/fakebox.js', 'utf8');
(async () => {
  const br = await chromium.launch();
  const ctx = await br.newContext({ viewport: { width: 360, height: 760 }, deviceScaleFactor: 3 });
  await ctx.addInitScript(fake);
  const p = await ctx.newPage(); const errs = []; p.on('pageerror', e => errs.push(e.message));
  await p.goto('http://localhost:8765/index.html'); await p.waitForTimeout(500); await p.click('#btBtn');
  await p.waitForFunction(() => BT.state === 'on' && D.map != null, null, { timeout: 8000 });
  await p.waitForFunction(() => D.bp > 20, null, { timeout: 60000 });
  await p.waitForTimeout(300);
  console.log(await p.evaluate(() => JSON.stringify({ map: D.map, bp: D.bp, rpm: D.rpm, baro })));
  await p.screenshot({ path: (process.env.OUT || '/tmp') + '/g24_brake.png', clip: { x: 0, y: 0, width: 360, height: 420 } });
  await p.waitForFunction(() => D.bp === 0 && D.rpm > 1500, null, { timeout: 60000 });
  console.log(await p.evaluate(() => JSON.stringify({ map: D.map, bp: D.bp, rpm: D.rpm })));
  await p.screenshot({ path: (process.env.OUT || '/tmp') + '/g24_cruise.png', clip: { x: 0, y: 0, width: 360, height: 420 } });
  console.log(errs.length ? 'FAIL page errors ' + errs : 'PASS no page errors'); if (errs.length) process.exitCode = 1;
  await br.close();
})();

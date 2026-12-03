// Traction control (page v20 / firmware v27): status bar + button, result toast, TC OFF on every gauge look,
// Setup "Turn TC off at every start". Screenshots: tc_<look>.png
const { chromium } = require('playwright'); const fs = require('fs');
const fake = fs.readFileSync(__dirname + '/fakebox.js', 'utf8');
const OUT = process.env.OUT || '/tmp';
let bad = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) bad++; };
(async () => {
  const br = await chromium.launch();
  const ctx = await br.newContext({ viewport: { width: 360, height: 760 }, deviceScaleFactor: 2 });
  await ctx.addInitScript(fake);
  const p = await ctx.newPage(); const errs = []; p.on('pageerror', e => errs.push(e.message));
  await p.goto('http://localhost:8765/index.html'); await p.waitForTimeout(400);
  ok(await p.evaluate(() => $('#tcBar').hidden), 'TC bar hidden before connecting');
  await p.click('#btBtn');
  await p.waitForFunction(() => BT.state === 'on' && D.tc != null, null, { timeout: 30000 });
  await p.waitForTimeout(300);
  ok(await p.evaluate(() => !$('#tcBar').hidden && /ON/.test($('#tcTxt').textContent) && $('#tcBtn').textContent === 'Turn TC off'),
     'TC bar shows ON with a Turn TC off button');
  // Transmit off: refused with the reason, nothing sent
  await p.click('#tcBtn'); await p.waitForTimeout(200);
  ok(await p.evaluate(() => /Needs Transmit on/.test($('#toast').textContent) && D.tc === 1), 'Transmit off: says it needs Transmit');
  // Transmit on: request goes over Bluetooth, result toast once, status flips
  await p.evaluate(() => post({ canTx: 1 }));
  await p.waitForFunction(() => !D.lo, null, { timeout: 5000 });
  await p.click('#tcBtn');
  await p.waitForFunction(() => D.tc === 0, null, { timeout: 5000 });
  await p.waitForTimeout(300);
  ok(await p.evaluate(() => /TC confirmed off/.test($('#toast').textContent)), 'result toast: TC confirmed off');
  ok(await p.evaluate(() => /OFF/.test($('#tcTxt').textContent) && $('#tcBtn').textContent === 'Turn TC on'), 'TC bar shows OFF, button turns it on');
  for (const t of ['lcd', 'analog', 'vfd']) {
    await p.evaluate(t => setTheme(t), t); await p.waitForTimeout(900);
    await p.screenshot({ path: `${OUT}/tc_${t}.png` });
  }
  await p.evaluate(() => setTheme('lcd'));
  await p.click('#tcBtn');
  await p.waitForFunction(() => D.tc === 1, null, { timeout: 5000 });
  ok(true, 'TC back on');
  // Setup option saves to the box
  await p.click('nav button[data-tab=setup]');
  await p.evaluate(() => { document.querySelector('details[data-sec=carsetup]').open = true; });
  await p.click('[data-k=tcAuto]'); await p.waitForTimeout(400);
  ok(await p.evaluate(() => C.tcAuto === 1), 'Turn TC off at every start saves');
  ok(!errs.length, 'no page errors' + (errs.length ? ': ' + errs.join(' | ') : ''));
  if (bad) process.exitCode = 1;
  await br.close();
})();

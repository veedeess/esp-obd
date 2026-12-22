// Page v32 (firmware v42): ESC / ABS words on every look, the G-meter tab and the status line; last corner with peaks and
// ESC / ABS time. Screenshots: slip_<look>.png, slip_g.png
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
  await p.click('#btBtn');
  await p.waitForFunction(() => BT.state === 'on' && Date.now() - lastMsg < 1500 && D.bal, null, { timeout: 30000 });
  const word = () => p.evaluate(() => slipWord());
  ok(await word() === '', 'nothing going on: no word');
  // a tenth of a second is enough, and the word stays about 2.5 s
  await p.evaluate(() => { FAKEBOX.esc = 1; }); await p.waitForTimeout(150); await p.evaluate(() => { FAKEBOX.esc = 0; }); await p.waitForTimeout(150);
  ok(await word() === 'ESC' && await p.evaluate(() => D.esc === 0), 'ESC stays after it ended');
  await p.waitForTimeout(700);
  ok(/ESC/.test(await p.$eval('#stat', e => e.textContent)), 'status line says ESC');
  await p.waitForTimeout(2300); ok(await word() === '', 'and goes away');
  await p.evaluate(() => { FAKEBOX.abs = 1; }); await p.waitForTimeout(250); ok(await word() === 'ABS', 'ABS');
  await p.evaluate(() => { FAKEBOX.esc = 1; FAKEBOX.bal = 25; }); await p.waitForTimeout(250); ok(await word() === 'ESC ABS', 'both');
  for (const t of ['lcd', 'analog', 'vfd']) { await p.evaluate(t => setTheme(t), t); await p.waitForTimeout(900); await p.screenshot({ path: `${OUT}/slip_${t}.png` }); }
  await p.waitForFunction(() => D.rpm > 5200, null, { timeout: 60000 }); await p.screenshot({ path: `${OUT}/slip_vfd_high.png` });
  await p.evaluate(() => { setTheme('lcd'); FAKEBOX.balI = [340, 4, -1, 0.7, 34, 25, 0, 25, 0, 0.1, 0]; });
  await p.click('nav button[data-tab=g]'); await p.waitForTimeout(1300); await p.screenshot({ path: `${OUT}/slip_g.png` });
  const txt = async b => p.evaluate(b => cornerTxt(b), b);
  ok(await p.$eval('#crnTxt', e => e.textContent) === 'Right, 0.70 g, 34 mph going in: understeer. Peaks: understeer 25%, oversteer 0%. ESC 0.1 s.', 'corner with ESC');
  ok(await txt([340, 5, 1, 0.57, 46, 12, 0, 12, 3, 0, 0.78]) === 'Left, 0.57 g, 46 mph going in: understeer. Peaks: understeer 12%, oversteer 3%. ABS 0.8 s.', 'corner with ABS');
  ok(/ESC 0\.02 s\.$/.test(await txt([340, 5, 1, 0.5, 30, 4, 0, 4, 3, 0.02, 0])), 'very short one keeps its hundredths');
  ok(await txt([340, 3, 1, 0.46, 38, 28, 0]) === 'Left, 0.46 g, 38 mph going in: understeer up to 28%.', 'box before v42: old wording');
  await p.evaluate(() => { FAKEBOX.bal = 16; }); await p.waitForTimeout(250); ok(await p.evaluate(() => D.balSt === 1), '16% gets its name');
  await p.evaluate(() => { FAKEBOX.bal = 13; }); await p.waitForTimeout(250); ok(await p.evaluate(() => D.balSt === 0), '13% does not');
  ok(!errs.length, 'no page errors ' + errs.join(' | '));
  await br.close(); console.log(bad ? `${bad} FAILED` : 'ALL PASSED'); process.exit(bad ? 1 : 0);
})();

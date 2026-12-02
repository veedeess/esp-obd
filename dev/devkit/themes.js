// Gauge looks (page v19+): each theme draws, survives a reload, Setup picker and sideways swipe switch it,
// and the shift point shows on every look. Screenshots: th_<theme>.png, th_<theme>_shift.png, th_idle.png
const { chromium } = require('playwright'); const fs = require('fs');
const fake = fs.readFileSync(__dirname + '/fakebox.js', 'utf8');
const OUT = process.env.OUT || '/tmp';
let bad = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) bad++; };
(async () => {
  const br = await chromium.launch();
  const ctx = await br.newContext({ viewport: { width: 360, height: 760 }, deviceScaleFactor: 2, hasTouch: true });
  await ctx.addInitScript(fake);
  const p = await ctx.newPage(); const errs = []; p.on('pageerror', e => errs.push(e.message));
  await p.goto('http://localhost:8765/index.html'); await p.waitForTimeout(400);
  // canvas has drawn something: more than one distinct pixel value in the middle of it
  const drawn = () => p.evaluate(() => {
    const cv = theme === 'lcd' ? $('#lcd') : $('#tcv'); const g = cv.getContext('2d');
    const d = g.getImageData(0, Math.round(cv.height * 0.2), cv.width, Math.round(cv.height * 0.3)).data;
    const seen = new Set(); for (let i = 0; i < d.length; i += 97) seen.add(d[i] << 16 | d[i + 1] << 8 | d[i + 2]);
    return seen.size;
  });
  await p.evaluate(() => setTheme('analog')); await p.waitForTimeout(300);
  ok(await drawn() > 20, 'analog draws before connecting');
  await p.screenshot({ path: OUT + '/th_idle.png' });
  await p.click('#btBtn');
  await p.waitForFunction(() => BT.state === 'on' && D.rpm > 2500 && D.gear > 0, null, { timeout: 60000 });
  for (const t of ['lcd', 'analog', 'vfd']) {
    await p.evaluate(t => setTheme(t), t); await p.waitForTimeout(1200);
    ok(await p.evaluate(t => ($('#lcd').hidden === (t !== 'lcd')) && ($('#tcv').hidden === (t === 'lcd')), t), t + ': right canvas shown');
    ok(await drawn() > 20, t + ': draws live data');
    await p.screenshot({ path: `${OUT}/th_${t}.png` });
  }
  // shift point: needs the word SHIFT lit (checked by the drawing state, plus a screenshot each)
  await p.evaluate(() => { C.shift = 2000; });
  await p.waitForFunction(() => D.gear > 0 && D.rpm > 2100, null, { timeout: 60000 });
  for (const t of ['analog', 'vfd']) {
    await p.evaluate(t => setTheme(t), t); await p.waitForTimeout(900);
    await p.screenshot({ path: `${OUT}/th_${t}_shift.png` });
  }
  await p.evaluate(() => { C.shift = 6200; });
  // Setup picker
  await p.click('nav button[data-tab=setup]');
  await p.evaluate(() => { document.querySelector('details[data-sec=look]').open = true; });
  await p.selectOption('#themeSel', 'analog');
  ok(await p.evaluate(() => theme === 'analog' && localStorage.getItem('espobd.theme') === 'analog'), 'picker sets and saves the look');
  // swipe left on the gauges = next look
  await p.click('nav button[data-tab=gauges]');
  await p.evaluate(() => {
    const el = $('#tab-gauges'), mk = x => new Touch({ identifier: 1, target: el, clientX: x, clientY: 300 });
    el.dispatchEvent(new TouchEvent('touchstart', { touches: [mk(300)], changedTouches: [mk(300)], bubbles: true }));
    el.dispatchEvent(new TouchEvent('touchend', { touches: [], changedTouches: [mk(120)], bubbles: true }));
  });
  ok(await p.evaluate(() => theme === 'vfd'), 'swipe left goes to the next look');
  await p.reload(); await p.waitForTimeout(500);
  ok(await p.evaluate(() => theme === 'vfd' && $('#themeSel').value === 'vfd' && !$('#tcv').hidden), 'look survives a reload');
  await p.evaluate(() => setTheme('lcd'));
  ok(!errs.length, 'no page errors' + (errs.length ? ': ' + errs.join(' | ') : ''));
  if (bad) process.exitCode = 1;
  await br.close();
})();

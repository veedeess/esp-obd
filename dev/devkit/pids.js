// Page v31 (firmware v41): mpg from the real fuel count (Setup > Car setup > Fuel says so), PID lists and air-fuel ratio in System info.
// Screenshot: pids_sys.png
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
  await p.waitForFunction(() => BT.state === 'on' && D.pids && D.econ, null, { timeout: 30000 });
  await p.click('nav button[data-tab=setup]');
  await p.evaluate(() => { document.querySelector('details[data-sec=bench]').open = document.querySelector('details[data-grp=sys]').open = true; });
  const sys = async (q, econ) => { await p.evaluate(([q, e]) => { FAKEBOX.pids = q; if (e) FAKEBOX.econ = e; }, [q, econ]); await p.waitForTimeout(1400); return p.$eval('#sys', e => e.textContent); };
  const L0 = 0xBE3EA813;
  let t = await sys([1, L0, 0x80020001, 0xFED08480, 0]);
  ok(/Engine PID listsBE3EA813 80020001 FED08480/.test(t), 'lists shown');
  ok(/Air-fuel ratiotarget only, not measured/.test(t), 'no 24/34: target only');
  await p.evaluate(() => document.querySelector('#sys').scrollIntoView({ block: 'end' })); await p.screenshot({ path: `${OUT}/pids_sys.png` });
  t = await sys([1, L0, 0x00001001, 0x10000011, 0]);   // 34 and 40; 44, 5C and 60
  ok(/Air-fuel ratioavailable: measured and target/.test(t) && /Engine also answersoil temp/.test(t), 'measured and target, oil temp');
  t = await sys([1, L0, 0x10000000, 0, 0]);            // 24, list ends there
  ok(/Air-fuel ratioavailable: measured(?! and)/.test(t) && /Engine also answersnothing new/.test(t), 'measured only (24)');
  t = await sys([1, L0, 0x80000000, 0, 0]);
  ok(/Air-fuel rationot available/.test(t), 'not available');
  ok(await p.evaluate(() => !!D.lo), 'fake box is listen-only');
  t = await sys([0, L0, 0, 0, 0]);
  ok(/Air-fuel rationot checked yet: turn on Transmit/.test(t) && !/PID lists/.test(t), 'says what is missing');
  const why = await p.evaluate(() => { const s = { lo: D.lo, ot: D.ot, st: D.st }, o = [];
    for (const [lo, ot, st] of [[0, 1, 'RUN'], [0, 0, 'ENGINE OFF'], [0, 0, 'RUN']]) { Object.assign(D, { lo, ot, st }); o.push(pidRows()[0][1]); }
    Object.assign(D, s); return o; });
  ok(/unplug the other scan tool/.test(why[0]) && /start the engine/.test(why[1]) && /asking now/.test(why[2]), 'other tool, engine off, asking');
  t = await sys([2, L0, 0, 0, 0]);
  ok(/didn't answer/.test(t), 'no answer');
  await p.evaluate(() => { document.querySelector('details[data-sec=carsetup]').open = true; });
  const tank = async e => { await p.evaluate(e => { FAKEBOX.econ = e; }, e); await p.waitForTimeout(1300); return p.evaluate(() => { fillTank(); return document.querySelector('#tankTxt').textContent; }); };
  ok(/fuel count, matched to 5 gal/.test(await tank([0.94, 5.1, 1])), 'real count, matched');
  ok(/fuel count, not matched to the fuel gauge yet/.test(await tank([1, 0, 1])), 'real count, not matched yet');
  ok(/Live mpg is an estimate/.test(await tank([1, 0, 0])), 'fallback says estimate');
  t = await p.evaluate(async () => { FAKEBOX.pids = undefined; await new Promise(r => setTimeout(r, 1300)); D.pids = undefined; fillSys(); return document.querySelector('#sys').textContent; });
  ok(!/Air-fuel/.test(t), 'older firmware: no row');
  ok(!errs.length, 'no page errors ' + errs.join(' | '));
  await br.close(); console.log(bad ? `${bad} FAILED` : 'ALL PASSED'); process.exit(bad ? 1 : 0);
})();

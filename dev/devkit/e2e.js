const { chromium } = require('playwright');
const fs = require('fs');
const fake = fs.readFileSync(__dirname + '/fakebox.js', 'utf8');
const sleep = ms => new Promise(r => setTimeout(r, ms));
(async () => {
  const br = await chromium.launch();
  const fails = [];
  const check = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails.push(m); };
  for (const mtu of [517, 23]) {
    const ctx = await br.newContext({ viewport: { width: 390, height: 844 }, deviceScaleFactor: 1 });
    await ctx.addInitScript(fake);
    const p = await ctx.newPage();
    const errs = [];
    p.on('pageerror', e => errs.push(e.message));
    p.on('console', m => { if (m.type() === 'error') errs.push(m.text()); });
    await p.goto(`http://localhost:8765/index.html?mtu=${mtu}`);
    await sleep(600);
    const stat = () => p.$eval('#stat', e => e.textContent);
    check(/Tap Connect/.test(await stat()), `[${mtu}] idle status: ${await stat()}`);
    await p.click('#btBtn');
    await p.waitForFunction(() => BT.state === 'on' && Date.now() - lastMsg < 1500, null, { timeout: 8000 }).catch(() => {});
    check(await p.evaluate(() => BT.state === 'on' && Date.now() - lastMsg < 1500), `[${mtu}] connected + live: ${await stat()}`);
    await sleep(120); check(await p.$eval('#btBtn', e => e.hidden), `[${mtu}] connect button hidden`);
    await sleep(1500);
    const fl = await p.evaluate(() => FAKEBOX.log.slice());
    check(fl.some(x => x.startsWith('/time?t=')) && fl.includes('/cfg'), `[${mtu}] sent /time and /cfg: ${fl.slice(0, 3).join(' ')}`);
    const d = await p.evaluate(() => ({ rpm: D.rpm, px: (D.px || '').length, ect: D.ect, shift: document.querySelector('[data-k=shift]').value, log: D.log, fw: D.fw }));
    check(d.rpm > 500 && d.px === 480 && d.ect === 196 && d.shift === '6200' && / v\d+$/.test(d.fw), `[${mtu}] data ${JSON.stringify(d)}`);
    if (mtu === 517) await p.screenshot({ path: (process.env.OUT || '/tmp') + '/' + 'gauges.png' });
    // codes
    await p.click('nav button[data-tab=setup]');
    await p.evaluate(() => { document.querySelector('details[data-sec=codes]').open = document.querySelector('details[data-grp=mods]').open = true; });
    await sleep(800);
    await p.click('#readDtc');
    await p.waitForFunction(() => /P0133/.test(document.querySelector('#dtcOut').textContent), null, { timeout: 6000 }).catch(() => {});
    check(/P0133/.test(await p.$eval('#dtcOut', e => e.textContent)), `[${mtu}] DTC read`);
    await p.click('#scanMods');
    await p.waitForFunction(() => /Found 5/.test(document.querySelector('#modInfo').textContent), null, { timeout: 12000 }).catch(() => {});
    check(/Found 5/.test(await p.$eval('#modInfo', e => e.textContent)), `[${mtu}] module scan: ${await p.$eval('#modInfo', e => e.textContent)}`);
    // recording, files and car connection groups (Setup)
    await p.evaluate(() => ['[data-sec=rec]', '[data-sec=files]', '[data-grp=fw]', '[data-sec=car]', '[data-grp=ids]'].forEach(s => { document.querySelector('details' + s).open = true; }));
    await sleep(1800);
    const ids = await p.$$eval('#ids .idrow', e => e.length);
    check(ids === 24, `[${mtu}] CAN IDs listed: ${ids}`);
    await p.click('#logStart');
    await sleep(1500);
    const rec = await p.$eval('#recInfo', e => e.textContent);
    check(/Recording rec_2026-11-04_\d+\.rec/.test(rec), `[${mtu}] logging: ${rec}`);
    await p.click('#markBtn'); await sleep(400);
    check(/Mark 1/.test(await p.$eval('#toast', e => e.textContent)), `[${mtu}] mark toast`);
    await p.click('#logStart'); await sleep(600);
    check(/Not recording/.test(await p.$eval('#recInfo', e => e.textContent)), `[${mtu}] log stopped`);
    check(/Box is on Bluetooth/.test(await p.$eval('#wifiInfo', e => e.textContent)), `[${mtu}] wifi hand-off info`);
    if (mtu === 517) await p.screenshot({ path: (process.env.OUT || '/tmp') + '/' + 'setup.png', fullPage: true });
    // setup save
    await p.click('nav button[data-tab=setup]');
    await p.evaluate(() => document.querySelectorAll('details.sec, details.grp').forEach(d => d.open = true));
    await p.fill('[data-k=shift]', '6100'); await p.dispatchEvent('[data-k=shift]', 'change');
    await sleep(500);
    check((await p.evaluate(() => FAKEBOX.log)).includes('/save?shift=6100') && (await p.evaluate(() => C.shift)) === 6100, `[${mtu}] save shift`);
    await p.fill('[data-k=lon]', '-84.55'); await p.dispatchEvent('[data-k=lon]', 'change'); await sleep(400);
    check((await p.evaluate(() => C.lon)) === -84.55, `[${mtu}] save negative lon`);
    const sys = await p.$eval('#sys', e => e.textContent);
    check(/connected, packet/.test(sys) && /Page20[0-9-]+ v[0-9]+/.test(sys), `[${mtu}] system rows: ${sys.slice(0, 90)}`);
    if (mtu === 517) await p.screenshot({ path: (process.env.OUT || '/tmp') + '/' + 'setup.png', fullPage: true });
    // drop + auto reconnect
    await p.evaluate(() => FAKEBOX.drop());
    await sleep(300);
    const s1 = await stat();
    check(/Retrying|Connecting|not in range/.test(s1) && !(await p.$eval('#btBtn', e => e.hidden)), `[${mtu}] after drop: ${s1}`);
    await p.waitForFunction(() => BT.state === 'on' && Date.now() - lastMsg < 1500, null, { timeout: 8000 }).catch(() => {});
    check(await p.evaluate(() => BT.state === 'on' && Date.now() - lastMsg < 1500), `[${mtu}] reconnected by itself`);
    // power off for a while, then key on: advert brings it back fast
    await p.evaluate(() => FAKEBOX.powerOff());
    await sleep(9000);
    check(/not in range/.test(await stat()), `[${mtu}] box off: ${await stat()}`);
    const t0 = Date.now();
    await p.evaluate(() => FAKEBOX.powerOn());
    await p.waitForFunction(() => BT.state === 'on' && Date.now() - lastMsg < 1500, null, { timeout: 20000 }).catch(() => {});
    check(await p.evaluate(() => BT.state === 'on' && Date.now() - lastMsg < 1500), `[${mtu}] key on -> connected in ${Date.now() - t0} ms`);
    check(!errs.length, `[${mtu}] no page errors ${errs.join(' | ')}`);
    await ctx.close();
  }
  // remembered device: auto-connect on open, no tap
  const ctx = await br.newContext({ viewport: { width: 390, height: 844 } });
  await ctx.addInitScript(fake);
  const p = await ctx.newPage();
  await p.goto('http://localhost:8765/index.html?remember=1');
  await p.waitForFunction(() => BT.state === 'on' && Date.now() - lastMsg < 1500, null, { timeout: 6000 }).catch(() => {});
  check(await p.evaluate(() => BT.state === 'on' && Date.now() - lastMsg < 1500), 'auto-connect on page open (remembered box)');
  const sw = await p.evaluate(async () => { const r = await navigator.serviceWorker.getRegistration(); return !!r; });
  check(sw, 'service worker registered');
  await br.close();
  console.log(fails.length ? `${fails.length} FAILED` : 'ALL PASSED');
  process.exit(fails.length ? 1 : 0);
})();

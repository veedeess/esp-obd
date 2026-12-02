const { chromium } = require('playwright');
(async () => {
  const br = await chromium.launch(), fails = [];
  const check = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails.push(m); };
  for (const auto of [1, 0]) {
    const p = await (await br.newContext({ viewport: { width: 390, height: 844 }, deviceScaleFactor: 2 })).newPage();
    const errs = []; p.on('pageerror', e => errs.push(e.message)); let btHit = 0;
    await p.route('http://box.test/**', async r => {
      const u = new URL(r.request().url());
      const J = o => r.fulfill({ contentType: 'application/json', body: JSON.stringify(o) });
      if (u.pathname === '/') return r.fulfill({ path: process.env.WIFI_HTML, contentType: 'text/html' });
      if (u.pathname === '/status') return J({ fw: '2026-11-30 v21', st: 'IDLE', sd: 1, log: '', cap: 0, tx: 0, lo: 1, ble: 0, bleOn: 0, blerr: auto ? '' : 'init failed', cli: 1, fps: 0, demo: 0, files: 1, auto, left: 431, heap: 118000 });
      if (u.pathname === '/logs') return J({ sd: 1, usedMB: 42, totalMB: 30436, cur: '', files: [{ n: 'drives.csv', s: 900, t: 1796077000 }] });
      if (u.pathname === '/bt') { btHit++; return r.fulfill({ body: 'ok' }); }
      r.fulfill({ status: 404, body: '' });
    });
    await p.goto('http://box.test/'); await p.waitForTimeout(1200);
    const left = await p.$eval('#modeLeft', e => e.textContent), sys = await p.$eval('#sys', e => e.textContent);
    if (auto) {
      check(left === "Back to Bluetooth in 8 min if this page isn't used", 'countdown: ' + left);
      check(/off in Files mode/.test(sys) && /115 KB/.test(sys), 'status rows: ' + sys);
      await p.screenshot({ path: (process.env.OUT || '/tmp') + '/' + 'wifi_v12.png' });
      await p.click('#btBtn'); await p.waitForTimeout(500);
      check(btHit === 1 && /Restarting into Bluetooth/.test(await p.$eval('#modeLeft', e => e.textContent)), 'Back to Bluetooth sends /bt');
      await p.waitForTimeout(3500);
      check(/Restarting/.test(await p.$eval('#modeLeft', e => e.textContent)), 'countdown not restored after tap');
    } else {
      check(/didn't start/.test(await p.$eval('#modeInfo', e => e.textContent)) && left === '', 'fallback text');
      check(/did not start: init failed/.test(sys), 'fallback status row');
    }
    check(!errs.length, 'no page errors ' + errs.join('|'));
  }
  await br.close(); process.exit(fails.length ? 1 : 0);
})();

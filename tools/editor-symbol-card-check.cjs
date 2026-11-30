// Usage: node tools/editor-symbol-card-check.cjs <screenshot folder> [a NorthRay Glyph .ttf with a symbol at U+E000]
// A bible page's NorthRay Glyph symbol (0.140): the editor loads Glyph's fonts from symbols.nrstudio.localhost (the page's
// policy must allow it), and a viewpoint chip and a name card show the symbol in that font, not a box.
const { chromium } = require('playwright');
const http = require('http'), fs = require('fs'), path = require('path');
const ROOT = path.join(__dirname, '..', 'apps', 'studio', 'web');
const S = process.argv[2] || '.', TTF = process.argv[3] || path.join(__dirname, '..', 'apps', 'studio', 'editor', 'test', 'fixtures', 'lantern-marks.ttf');
const srv = http.createServer((q, r) => {
  const f = path.join(ROOT, decodeURIComponent(q.url.split('?')[0]));
  fs.readFile(f, (e, d) => { if (e) { r.writeHead(404); r.end(); return; }
    const ext = path.extname(f); r.writeHead(200, {'Content-Type': {'.html':'text/html','.js':'text/javascript','.css':'text/css'}[ext] || 'application/octet-stream'}); r.end(d); });
}).listen(8769, '127.0.0.1');
let failed = 0;
const check = (ok, what) => { console.log((ok ? 'ok   ' : 'FAIL ') + what); if (!ok) failed++; };
(async () => {
  const b = await chromium.launch();
  const page = await b.newPage({ viewport: { width: 1000, height: 640 } });
  const csp = [];
  page.on('console', (m) => { if (/Content Security Policy/i.test(m.text())) csp.push(m.text()); });
  await page.route('https://symbols.nrstudio.localhost/**', (r) => r.fulfill({ status: 200, contentType: 'font/ttf', body: fs.readFileSync(TTF), headers: { 'Access-Control-Allow-Origin': '*' } }));
  await page.addInitScript(() => {
    const ls = [];
    window.chrome = { webview: { postMessage: () => {}, addEventListener: (t, f) => ls.push(f) } };
    window.__send = m => ls.forEach(f => f({ data: m }));
  });
  page.on('pageerror', e => { console.log('ERR', e.message); failed++; });
  await page.goto('http://127.0.0.1:8769/editor.html');
  await page.waitForTimeout(400);
  const icon = { symbol: '', colour: '#3E7BD6', ink: '#FFFFFF', initials: 'IM' };
  await page.evaluate((icon) => {
    window.__send({ type: 'view', settings: {}, names: [{ id: 'e1', name: 'Isla Merrow', names: ['Isla Merrow'], kind: 'Character', icon, summary: 'The keeper\'s apprentice.' }] });
    window.__send({ type: 'symbols', fonts: [{ family: 'Lantern Marks', url: 'https://symbols.nrstudio.localhost/lantern-marks.ttf?v=1' }], chars: [] });
    window.__send({ type: 'load', id: 'n1', title: 'The Lamp Goes Out', chapters: [{ id: 'n1', title: 'The Lamp Goes Out', kind: 'chapter', depth: 0 }],
      doc: { type: 'doc', content: [{ type: 'paragraph', content: [{ type: 'text', text: 'Isla Merrow climbed the stair. ' }] }] },
      language: 'en-GB' });
    window.__send({ type: 'head', head: { pov: { id: 'e1', name: 'Isla Merrow', ...icon } } });
  }, icon);
  await page.waitForTimeout(1200);
  const r = await page.evaluate(async () => {
    await document.fonts.ready;
    const loaded = [...document.fonts].filter((f) => f.family.replace(/"/g, '') === 'Lantern Marks').map((f) => f.status);
    const sym = document.querySelector('.cchip.pov .nr-icon .mark.sym');
    return { loaded, chipFont: sym ? getComputedStyle(sym).fontFamily : null, chipText: sym ? sym.textContent : null,
             check: document.fonts.check('20px "Lantern Marks"', '') };
  });
  console.log(JSON.stringify(r));
  check(r.loaded.includes('loaded'), "Glyph's font loads from symbols.nrstudio.localhost");
  check(!csp.length, 'the page policy allows it' + (csp.length ? ': ' + csp[0] : ''));
  check(r.chipText === '' && /Lantern Marks/.test(r.chipFont || ''), "the viewpoint chip's symbol is set in Glyph's font first");
  await page.screenshot({ path: path.join(S, 'symbol-chip.png'), clip: { x: 0, y: 60, width: 1000, height: 330 } });
  // The name card on hovering the name.
  const nm = await page.$('.ProseMirror .wl');
  if (nm) { await nm.hover(); await page.waitForTimeout(900); }
  const card = await page.evaluate(() => { const s = document.querySelector('.nc-pic .nr-icon .mark.sym'); return s ? getComputedStyle(s).fontFamily : null; });
  check(card && /Lantern Marks/.test(card), "the name card's symbol is set in Glyph's font first");
  await page.screenshot({ path: path.join(S, 'symbol-card.png') });
  // With a picture: the symbol is a badge on its corner, and must be big enough to see (0.141).
  await page.mouse.move(5, 600);
  await page.waitForTimeout(400);
  const png = 'iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mN8z8DwHwAFhAJ/wlseKgAAAABJRU5ErkJggg==';
  await page.route('https://objects.nrstudio.localhost/**', (r) => r.fulfill({ status: 200, contentType: 'image/png', body: Buffer.from(png, 'base64') }));
  const blob = 'ab'.repeat(32);
  await page.evaluate(([icon, blob]) => {
    window.__send({ type: 'view', settings: {}, names: [{ id: 'e1', name: 'Isla Merrow', names: ['Isla Merrow'], kind: 'Character', icon: { ...icon, image: blob }, image: blob, summary: 'The keeper\'s apprentice.' }] });
  }, [icon, blob]);
  await page.waitForTimeout(500);
  const nm2 = await page.$('.ProseMirror .wl');
  if (nm2) { await nm2.hover(); await page.waitForTimeout(900); }
  const badge = await page.evaluate(() => {
    const s = document.querySelector('.nc-pic .nr-icon .badge .mark.sym');
    if (!s) return null;
    const r = s.getBoundingClientRect(), b = s.parentElement.getBoundingClientRect();
    return { font: getComputedStyle(s).fontFamily, size: parseFloat(getComputedStyle(s).fontSize), w: r.width, badge: b.width };
  });
  console.log(JSON.stringify(badge));
  check(badge && /Lantern Marks/.test(badge.font) && badge.size >= 14 && badge.size <= badge.badge, "the badge's symbol is in Glyph's font and big enough to see");
  await page.screenshot({ path: path.join(S, 'symbol-badge.png') });
  await b.close(); srv.close();
  console.log(failed ? failed + ' failed' : 'all passed');
  process.exit(failed ? 1 : 0);
})();

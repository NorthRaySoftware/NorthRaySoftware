// Usage: node tools/editor-names-check.cjs <screenshot folder>  (needs Playwright with Chromium).
// Bible names in colour (0.127): loads the real editor with demo-world entries and checks which names are
// coloured, in what colour and at what contrast, the shared-name and shared-surname rules, Aa's switches,
// and the dark theme. Prints what it found; exits 1 on a failed check.
const { chromium } = require('playwright');
const http = require('http'), fs = require('fs'), path = require('path');
const ROOT = path.join(__dirname, '..', 'apps', 'studio', 'web');
const S = process.argv[2] || '.';
const srv = http.createServer((q, r) => {
  const f = path.join(ROOT, decodeURIComponent(q.url.split('?')[0]));
  fs.readFile(f, (e, d) => { if (e) { r.writeHead(404); r.end(); return; }
    const ext = path.extname(f); r.writeHead(200, {'Content-Type': {'.html':'text/html','.js':'text/javascript','.css':'text/css','.json':'application/json'}[ext] || 'application/octet-stream'}); r.end(d); });
}).listen(8767, '127.0.0.1');
const para = (t) => ({ type: 'paragraph', attrs: { style: 'body' }, content: [{ type: 'text', text: t }] });
const doc = { type: 'doc', content: [
  para('Isla Merrow climbed the Needle at dusk while Tomas waited in Saltmarket.'),
  para('Reed had not slept. Ada Reed said nothing, and the Tide Guild met at Harrow Point.'),
  para('Merrow lit the Great Lamp. Old Gull watched from Gullstone, and Wren hummed.'),
] };
const names = [
  { id: 'e1', name: 'Isla Merrow', names: ['Isla Merrow', 'the Keeper'], kind: 'Character', icon: { colour: '#E8C547' } },   // pale yellow: must be darkened
  { id: 'e2', name: 'Tomas Reed', names: ['Tomas Reed', 'Old Gull'], kind: 'Character', icon: { colour: '#3E7BD6' } },
  { id: 'e3', name: 'Ada Reed', names: ['Ada Reed'], kind: 'Character', icon: { colour: '#B3439E' } },
  { id: 'e4', name: 'Saltmarket', names: ['Saltmarket'], kind: 'Place', icon: { colour: '#2E9A6C' } },
  { id: 'e5', name: 'Harrow Point', names: ['Harrow Point'], kind: 'Place' },                       // no colour sent: its kind's
  { id: 'e6', name: 'The Tide Guild', names: ['The Tide Guild', 'Tide Guild'], kind: 'Group', icon: { colour: '#7D5BD0' } },
  { id: 'e7', name: 'Wren Calloway', names: ['Wren Calloway'], kind: 'Character', icon: { colour: '#C9476A' } },
  { id: 'e8', name: 'Wren', names: ['Wren'], kind: 'Creature', icon: { colour: '#C26A2E' } },        // shares "Wren"
];
let failed = 0;
const check = (ok, what) => { console.log((ok ? 'ok   ' : 'FAIL ') + what); if (!ok) failed++; };
(async () => {
  const b = await chromium.launch();
  const page = await b.newPage({ viewport: { width: 1000, height: 640 } });
  await page.addInitScript(() => {
    const ls = [];
    window.chrome = { webview: { postMessage: () => {}, addEventListener: (t, f) => ls.push(f) } };
    window.__send = m => ls.forEach(f => f({ data: m }));
  });
  page.on('pageerror', e => { console.log('ERR', e.message); failed++; });
  await page.goto('http://127.0.0.1:8767/editor.html');
  await page.waitForTimeout(400);
  const load = async (settings, dark) => {
    await page.evaluate(([doc, names, settings, dark]) => {
      window.__send({ type: 'view', settings, names });
      window.__send({ type: 'load', id: 'n1', title: 'The Lamp Goes Out', chapters: [{ id: 'n1', title: 'The Lamp Goes Out', kind: 'chapter', depth: 0, words: 40 }], doc, language: 'en-GB', dark });
    }, [doc, names, settings, dark]);
    await page.waitForTimeout(700);
  };
  const scan = () => page.evaluate(() => {
    const lum = (c) => { const m = c.match(/[\d.]+/g).slice(0, 3).map(Number).map((v) => { v /= 255; return v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4); }); return 0.2126 * m[0] + 0.7152 * m[1] + 0.0722 * m[2]; };
    const bg = getComputedStyle(document.querySelector('article')).backgroundColor;
    return [...document.querySelectorAll('.ProseMirror .wl')].map((el) => {
      const cs = getComputedStyle(el), a = lum(cs.color), bl = lum(bg);
      return { text: el.textContent, cls: el.className, color: cs.color, deco: cs.textDecorationLine, ratio: (Math.max(a, bl) + 0.05) / (Math.min(a, bl) + 0.05) };
    });
  });
  await load({}, false);
  let s = await scan();
  console.log(s.map((x) => `${x.text} | ${x.color} | ${x.deco} | ${x.ratio.toFixed(2)}`).join('\n'));
  const by = (t) => s.filter((x) => x.text === t);
  check(by('Isla Merrow').length === 1 && by('Isla Merrow')[0].ratio >= 4.5, 'pale yellow Isla Merrow is darkened to 4.5:1 or more');
  check(by('Tomas').length === 1 && /wl-col/.test(by('Tomas')[0].cls) && by('Tomas')[0].ratio >= 4.5, 'Tomas alone (first name) is coloured, at 4.5:1');
  check(by('Ada Reed').length === 1 && by('Ada Reed')[0].color === 'rgb(179, 67, 158)', 'a colour that already reads is used exactly');
  check(by('Reed').length === 0, 'Reed alone (shared surname) is plain');
  check(by('Merrow').length === 1, 'Merrow alone (her surname, not shared) is coloured');
  check(by('Old Gull').length === 1 && !/wl-shared/.test(by('Old Gull')[0].cls), 'an other name, whole, is coloured');
  check(by('Gull').length === 0, 'an other name is not split into parts ("Gull" alone is plain)');
  check(by('Harrow Point').length === 1 && by('Harrow Point')[0].ratio >= 4.5, 'an entry with no colour takes its kind\'s');
  check(by('Wren').length === 1 && /wl-shared/.test(by('Wren')[0].cls) && by('Wren')[0].deco.includes('underline'), 'Wren, shared by two entries: neutral with a dotted line');
  check(s.filter((x) => !/wl-shared/.test(x.cls)).every((x) => x.deco === 'none'), 'no underline on any unshared name');
  check(s.every((x) => x.ratio >= 4.5), 'every name reads at 4.5:1 on the light page');
  await page.screenshot({ path: S + '/names-light.png' });
  // Aa: Places off.
  await load({ nameKindsOff: ['Place'] }, false);
  s = await scan();
  check(by('Saltmarket').length === 1 && !/wl-col/.test(by('Saltmarket')[0].cls), 'Places switched off: Saltmarket is plain but still a link');
  check(by('Tomas').length === 1 && /wl-col/.test(by('Tomas')[0].cls), 'characters stay coloured');
  await page.click('#viewbtn'); await page.waitForTimeout(300);
  const kinds = await page.$$eval('#vm-kinds label', (l) => l.map((x) => x.textContent.trim() + (x.querySelector('input').checked ? '+' : '-')));
  console.log('Aa kinds:', kinds.join(', '));
  check(kinds.includes('Places-') && kinds.includes('Characters+'), 'Aa lists each kind with its switch');
  await page.screenshot({ path: S + '/names-aa.png' });
  await page.keyboard.press('Escape');
  // Colour off.
  await load({ nameColour: false }, false);
  s = await scan();
  check(s.length > 0 && s.every((x) => !/wl-col/.test(x.cls)), 'Colour bible names off: names plain, still linked');
  // Dark theme.
  await load({}, true);
  s = await scan();
  check(s.every((x) => x.ratio >= 4.5), 'every name reads at 4.5:1 on the dark page');
  await page.screenshot({ path: S + '/names-dark.png' });
  // Warm night paper.
  await load({ paper: 'night' }, true);
  s = await scan();
  check(s.every((x) => x.ratio >= 4.5), 'every name reads at 4.5:1 on warm night paper');
  await b.close(); srv.close();
  console.log(failed ? failed + ' failed' : 'all passed');
  process.exit(failed ? 1 : 0);
})();

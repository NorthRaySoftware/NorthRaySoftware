// Usage: node tools/editor-bookcard-check.cjs <screenshot folder>  (needs Playwright with Chromium).
// The name card as of the book being written (0.189): loads the real editor with a name that carries a book, an age
// and that book's note, hovers it, and checks the card shows them; one with none shows no book band.
const { chromium } = require('playwright');
const http = require('http'), fs = require('fs'), path = require('path');
const ROOT = path.join(__dirname, '..', 'apps', 'studio', 'web');
const S = process.argv[2] || '.';
const srv = http.createServer((q, r) => {
  const f = path.join(ROOT, decodeURIComponent(q.url.split('?')[0]));
  fs.readFile(f, (e, d) => { if (e) { r.writeHead(404); r.end(); return; }
    const ext = path.extname(f); r.writeHead(200, {'Content-Type': {'.html':'text/html','.js':'text/javascript','.css':'text/css','.json':'application/json'}[ext] || 'application/octet-stream'}); r.end(d); });
}).listen(8768, '127.0.0.1');
const para = (t) => ({ type: 'paragraph', attrs: { style: 'body' }, content: [{ type: 'text', text: t }] });
const doc = { type: 'doc', content: [para('Isla Merrow climbed the Needle at dusk while Tomas Reed waited.')] };
const names = [
  { id: 'e1', name: 'Isla Merrow', names: ['Isla Merrow'], kind: 'Character', summary: 'Keeper of the lamp.', details: 'Title: Keeper of Harrow Point\n',
    book: 'Keepers of the Light 2: The Drowned Bell', age: '20 (born 320 years ago)', bookNote: 'Wakes on the shore with no memory of the storm.', changed: true },
  { id: 'e2', name: 'Tomas Reed', names: ['Tomas Reed'], kind: 'Character', summary: 'The old keeper.', details: '', book: 'Keepers of the Light 2: The Drowned Bell', bookNote: '', changed: false },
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
  await page.goto('http://127.0.0.1:8768/editor.html');
  await page.waitForTimeout(400);
  await page.evaluate(([doc, names]) => {
    window.__send({ type: 'view', settings: {}, names });
    window.__send({ type: 'load', id: 'n1', title: 'The Lamp Goes Out', chapters: [{ id: 'n1', title: 'The Lamp Goes Out', kind: 'chapter', depth: 0, words: 12 }], doc, language: 'en-GB' });
  }, [doc, names]);
  await page.waitForTimeout(700);
  const hover = async (text) => {
    const el = page.locator('.ProseMirror .wl', { hasText: text }).first();
    await el.hover();
    await page.waitForTimeout(900);
    return page.evaluate(() => { const c = document.getElementById('namecard'); return c && !c.hidden ? c.innerText : ''; });
  };
  let t = await hover('Isla');
  console.log(t);
  check(/In Keepers of the Light 2: The Drowned Bell/i.test(t), 'the card names the book being written');
  check(/Age 20 \(born 320 years ago\)/.test(t), 'the card gives their age in that book');
  check(/Wakes on the shore/.test(t), "the card shows that book's note");
  await page.screenshot({ path: path.join(S, 'bookcard.png') });
  await page.mouse.move(5, 600); await page.waitForTimeout(600);
  t = await hover('Tomas');
  check(t && !/In Keepers of the Light 2/i.test(t), 'a card with nothing for this book has no book band');
  await b.close(); srv.close();
  process.exit(failed ? 1 : 0);
})();

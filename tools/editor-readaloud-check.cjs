// Usage: node tools/editor-readaloud-check.cjs [screenshot folder]  (needs Playwright with Chromium).
// Read aloud in the real editor (0.184): the sentence being read lit and kept in view, the language words it leaves
// out underlined, the light taken away when reading stops, and who says a line set from the right-click menu (the
// paragraph's place and dialogue reported to the host, the speaker saved with the text).
const { chromium } = require('playwright');
const http = require('http'), fs = require('fs'), path = require('path');
const ROOT = path.join(__dirname, '..', 'apps', 'studio', 'web');
const S = process.argv[2] || '';
const srv = http.createServer((q, r) => {
  const f = path.join(ROOT, decodeURIComponent(q.url.split('?')[0]));
  fs.readFile(f, (e, d) => { if (e) { r.writeHead(404); r.end(); return; }
    const ext = path.extname(f); r.writeHead(200, {'Content-Type': {'.html':'text/html','.js':'text/javascript','.css':'text/css','.json':'application/json'}[ext] || 'application/octet-stream'}); r.end(d); });
}).listen(8771, '127.0.0.1');
let failed = 0;
const check = (ok, what) => { console.log((ok ? 'ok   ' : 'FAIL ') + what); if (!ok) failed++; };
const para = (t) => ({ type: 'paragraph', attrs: { style: 'body' }, content: [{ type: 'text', text: t }] });
const filler = 'The road ran on between the hedges, and the evening came down slowly over the fields while nobody spoke.';
const doc = { type: 'doc', content: [
  { type: 'heading', attrs: { level: 2 }, content: [{ type: 'text', text: 'The Harbour' }] },
  para('Ada looked out at the water. \u201CThe boats are late,\u201D she said. Tom shrugged.'),
  para('\u201CThey always are,\u201D said Tom. \u201CSael will bring them in.\u201D'),
  ...Array.from({ length: 14 }, () => para(filler)),
  para('At last the lamps were lit along the quay. Sael waved from the end of it.'),
] };
(async () => {
  const b = await chromium.launch();
  const page = await b.newPage({ viewport: { width: 900, height: 620 } });
  const out = [];
  await page.exposeFunction('__post', m => out.push(typeof m === 'string' ? JSON.parse(m) : m));
  await page.addInitScript(() => {
    const ls = [];
    window.chrome = { webview: { postMessage: m => window.__post(m), addEventListener: (t, f) => ls.push(f) } };
    window.__send = m => ls.forEach(f => f({ data: m }));
  });
  page.on('pageerror', e => { console.log('ERR', e.message); failed++; });
  await page.goto('http://127.0.0.1:8771/editor.html');
  await page.waitForTimeout(400);
  await page.evaluate((doc) => {
    window.__send({ type: 'view', settings: {}, names: [] });
    window.__send({ type: 'load', id: 'n1', title: 'Chapter One', chapters: [{ id: 'n1', title: 'Chapter One', kind: 'chapter', depth: 0, words: 300 }], doc, placeholder: '', language: 'en-GB', dark: false });
  }, doc);
  await page.waitForTimeout(900);

  // The second sentence of block 1 ("The boats are late," she said.) lit: UTF-16 places 29 to 60.
  const b1 = 'Ada looked out at the water. \u201CThe boats are late,\u201D she said. Tom shrugged.';
  const from = b1.indexOf('\u201C'), to = b1.indexOf(' Tom');
  await page.evaluate(([f, t]) => window.__send({ type: 'readHighlight', block: 1, from: f, to: t }), [from, to]);
  await page.waitForTimeout(300);
  const lit = await page.$$eval('.reading', (els) => els.map((e) => e.textContent).join(''));
  check(lit === '\u201CThe boats are late,\u201D she said.', 'the sentence being read is lit: ' + JSON.stringify(lit));
  if (S) await page.screenshot({ path: S + '/readaloud-lit.png' });

  // The last paragraph, far down: lit and scrolled into view.
  await page.evaluate(() => window.__send({ type: 'readHighlight', block: 17, from: 0, to: 40 }));
  await page.waitForTimeout(900);
  const inView = await page.$eval('.reading', (e) => { const r = e.getBoundingClientRect(); return r.top > 0 && r.bottom < window.innerHeight; });
  check(inView, 'a sentence further down is brought into view');
  check((await page.$$('.reading')).length >= 1 && (await page.$eval('.reading', (e) => e.textContent)).startsWith('At last'), 'the light moved to the new sentence');

  // Left-out words underlined, every use, any case.
  await page.evaluate(() => window.__send({ type: 'readSkipped', words: ['sael'] }));
  await page.waitForTimeout(200);
  const skipped = await page.$$eval('.read-skipped', (els) => els.map((e) => e.textContent));
  check(skipped.length === 2 && skipped.every((t) => t === 'Sael'), 'left-out words underlined: ' + JSON.stringify(skipped));
  if (S) await page.screenshot({ path: S + '/readaloud-skipped.png' });

  // Reading stopped: the light goes, the underlines stay.
  await page.evaluate(() => window.__send({ type: 'readHighlight', block: -1, from: 0, to: 0 }));
  await page.waitForTimeout(200);
  check((await page.$$('.reading')).length === 0 && (await page.$$('.read-skipped')).length === 2, 'stopping takes the light away and keeps the underlines');

  // A right-click on the dialogue paragraph tells the host which paragraph, that it has dialogue, and who it's set to.
  await page.evaluate(() => window.scrollTo(0, 0));
  await page.evaluate(() => { const s = document.getElementById('scroller'); if (s) s.scrollTop = 0; });
  await page.waitForTimeout(300);
  const p2 = await page.$('#page p:nth-of-type(2)');
  await p2.click({ button: 'right' });
  await page.waitForTimeout(200);
  const ctx = out.filter((m) => m.type === 'contextPara').pop();
  check(ctx && ctx.block === 2 && ctx.quoted === true && ctx.speaker === '', 'right-click reports the paragraph: ' + JSON.stringify(ctx));
  await page.keyboard.press('Escape');

  // Who says it, set by the host: saved with the text, and back to "work it out" again.
  await page.evaluate(() => window.__send({ type: 'setSpeaker', block: 2, speaker: 'tom' }));
  await page.evaluate(() => window.__send({ type: 'flush' }));
  await page.waitForTimeout(300);
  const saved = out.filter((m) => m.type === 'change').pop();
  const sp = saved && saved.doc.content[2].attrs.speaker;
  check(sp === 'tom', 'the speaker is kept with the paragraph: ' + JSON.stringify(sp));
  await (await page.$('#page p:nth-of-type(2)')).click({ button: 'right' });   // the paragraph was redrawn with its speaker
  await page.waitForTimeout(200);
  check(out.filter((m) => m.type === 'contextPara').pop().speaker === 'tom', 'right-click now says who it is set to');
  await page.keyboard.press('Escape');
  await page.evaluate(() => window.__send({ type: 'setSpeaker', block: 2, speaker: '' }));
  await page.evaluate(() => window.__send({ type: 'flush' }));
  await page.waitForTimeout(300);
  check(!out.filter((m) => m.type === 'change').pop().doc.content[2].attrs.speaker, 'cleared again');

  // A narration paragraph isn't offered.
  await (await page.$('#page p:nth-of-type(4)')).click({ button: 'right' });
  await page.waitForTimeout(200);
  check(out.filter((m) => m.type === 'contextPara').pop().quoted === false, 'a paragraph without dialogue says so');

  await b.close();
  srv.close();
  console.log(failed ? failed + ' failed' : 'all passed');
  process.exit(failed ? 1 : 0);
})();

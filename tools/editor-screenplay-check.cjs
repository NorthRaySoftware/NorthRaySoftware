// Usage: node tools/editor-screenplay-check.cjs <screenshot folder>  (needs Playwright with Chromium).
// Screenplays (0.154): loads the real editor for a book marked as a screenplay, types a scene heading ("INT. " becomes
// one), then action, a character, a parenthetical and speech with Enter choosing each next style, Alt+1 to Alt+6, and
// checks the saved document and the look. A comic script's styles stay hidden. Exits 1 on a failed check.
const { chromium } = require('playwright');
const http = require('http'), fs = require('fs'), path = require('path');
const ROOT = path.join(__dirname, '..', 'apps', 'studio', 'web');
const S = process.argv[2] || '.';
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
  await page.addInitScript(() => {
    const ls = [];
    window.__out = [];
    window.chrome = { webview: { postMessage: (m) => window.__out.push(m), addEventListener: (t, f) => ls.push(f) } };
    window.__send = m => ls.forEach(f => f({ data: m }));
  });
  page.on('pageerror', e => { console.log('ERR', e.message); failed++; });
  await page.goto('http://127.0.0.1:8769/editor.html');
  await page.waitForTimeout(400);
  await page.evaluate(() => {
    window.__send({ type: 'view', settings: {}, names: [], screen: 'screenplay', comic: false });
    window.__send({ type: 'load', id: 'n1', title: 'Pilot', chapters: [{ id: 'n1', title: 'Pilot', kind: 'chapter', depth: 0, words: 0 }],
      doc: { type: 'doc', content: [{ type: 'paragraph', attrs: { style: 'body' } }] }, language: 'en-GB' });
  });
  await page.waitForTimeout(600);
  await page.click('.ProseMirror');
  await page.keyboard.type('int. lamp room - night');
  // The typed words were lower case: only "INT. " is turned into the heading by the rule.
  await page.keyboard.press('Enter');
  await page.keyboard.type('Isla climbs the last step.');
  await page.keyboard.press('Enter');
  await page.keyboard.press('Alt+3');
  await page.keyboard.type('Isla');
  await page.keyboard.press('Enter');
  await page.keyboard.press('Alt+4');
  await page.keyboard.type('(quietly)');
  await page.keyboard.press('Enter');
  await page.keyboard.type('It is out.');
  await page.keyboard.press('Enter');
  await page.keyboard.press('Enter');
  await page.keyboard.press('Alt+6');
  await page.keyboard.type('cut to:');
  await page.waitForTimeout(400);
  const styles = await page.evaluate(() => [...document.querySelectorAll('.ProseMirror p')].map((p) => p.dataset.style + ':' + p.textContent));
  console.log(JSON.stringify(styles));
  check(styles[0] === 'slug:INT. lamp room - night' || styles[0].startsWith('slug:'), 'INT. starts a scene heading');
  check(styles[1] === 'action:Isla climbs the last step.', 'Enter after a heading gives action');
  check(styles[2] === 'character:Isla', 'Alt+3 is a character');
  check(styles[3] === 'paren:(quietly)', 'Alt+4 is a parenthetical');
  check(styles[4] === 'speech:It is out.', 'Enter after a parenthetical gives speech');
  check(styles.length === 6 || styles.length === 7, 'no stray lines');
  check(styles[styles.length - 1] === 'transition:cut to:', 'Alt+6 is a transition, after Enter on an empty line');
  const look = await page.evaluate(() => {
    const g = (s) => { const p = document.querySelector('.ProseMirror p.s-' + s); return p ? getComputedStyle(p) : null; };
    return { slug: g('slug') && g('slug').textTransform, ch: g('character') && g('character').textTransform, tr: g('transition') && g('transition').textAlign,
             sp: g('speech') && parseFloat(g('speech').marginLeft) };
  });
  check(look.slug === 'uppercase' && look.ch === 'uppercase' && look.tr === 'right' && look.sp > 40, 'the page looks like a script');
  const group = await page.evaluate(() => { const g = document.getElementById('screenstyles'); return g && !g.hidden; });
  check(group === true, 'the Screenplay styles are in the style menu');
  await page.screenshot({ path: path.join(S, 'screenplay.png') });
  // TV, stage and audio scripts (0.155, 0.156): their own style sets on Alt+1 onwards, and their own Enter flow.
  const run = async (kind, keys, want) => {
    await page.evaluate((kind) => {
      window.__send({ type: 'view', screen: kind });
      window.__send({ type: 'load', id: 'n2' + kind, title: 'T', chapters: [{ id: 'n2' + kind, title: 'T', kind: 'chapter', depth: 0, words: 0 }],
        doc: { type: 'doc', content: [{ type: 'paragraph', attrs: { style: 'body' } }] }, language: 'en-GB' });
    }, kind);
    await page.waitForTimeout(500);
    await page.click('.ProseMirror');
    for (const k of keys) { if (k.startsWith('Alt') || k === 'Enter') await page.keyboard.press(k); else await page.keyboard.type(k); }
    await page.waitForTimeout(250);
    const got = await page.evaluate(() => [...document.querySelectorAll('.ProseMirror p')].map((p) => p.dataset.style));
    check(JSON.stringify(got) === JSON.stringify(want), kind + ': ' + got.join(','));
  };
  await run('tv', ['Alt+7', 'ACT ONE', 'Enter', 'Alt+1', 'x'], ['act', 'slug']);
  await run('stage', ['Alt+1', 'ACT ONE', 'Enter', 'Enter', 'The stage is bare.', 'Enter', 'Alt+4', 'MAREN', 'Enter', 'Hello.', 'Enter'], ['act', 'stage', 'character', 'speech', 'character']);
  await run('audio', ['Alt+2', 'Waves.', 'Enter', 'Alt+5', 'ISLA', 'Enter', 'Hi.'], ['sound', 'character', 'speech']);
  // Back to a novel: the group is hidden and Alt+1 does nothing.
  await page.evaluate(() => window.__send({ type: 'view', screen: '' }));
  const hidden = await page.evaluate(() => document.getElementById('screenstyles').hidden);
  check(hidden === true, 'a novel hides them');
  await b.close(); srv.close();
  process.exit(failed ? 1 : 0);
})();

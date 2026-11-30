// Usage: node tools/editor-inner-check.cjs <screenshot folder>  (needs Playwright with Chromium).
// Inner text (0.139): loads the real editor with a chapter holding a thought and telepathy, sends the book's styles
// and their look as the app does, and checks the look (italic, small capitals, quotation marks round it, a colour),
// marking words with the app's Mark as command and with Alt+Shift+letter, taking it off again, and that the saved
// document carries the mark. Prints what it found; exits 1 on a failed check.
const { chromium } = require('playwright');
const http = require('http'), fs = require('fs'), path = require('path');
const ROOT = path.join(__dirname, '..', 'apps', 'studio', 'web');
const S = process.argv[2] || '.';
const srv = http.createServer((q, r) => {
  const f = path.join(ROOT, decodeURIComponent(q.url.split('?')[0]));
  fs.readFile(f, (e, d) => { if (e) { r.writeHead(404); r.end(); return; }
    const ext = path.extname(f); r.writeHead(200, {'Content-Type': {'.html':'text/html','.js':'text/javascript','.css':'text/css','.json':'application/json'}[ext] || 'application/octet-stream'}); r.end(d); });
}).listen(8768, '127.0.0.1');
const t = (text, marks) => (marks ? { type: 'text', text, marks } : { type: 'text', text });
const inner = (style) => [{ type: 'inner', attrs: { style } }];
const doc = { type: 'doc', content: [
  { type: 'paragraph', attrs: { style: 'body' }, content: [t('Isla set the lamp down. '), t('Not again,', inner('thought')), t(' and she climbed.')] },
  { type: 'paragraph', attrs: { style: 'body' }, content: [t('Far off, the keeper called: '), t('Come home before the tide.', inner('telepathy'))] },
  { type: 'paragraph', attrs: { style: 'body' }, content: [t('The gulls wheeled overhead and the light held.')] },
] };
// As innertext::editorCss writes it for the built-in styles, with telepathy in double quotes and a colour.
const css = ".it-thought{font-style:italic;}.it-thought em{font-style:normal;}" +
  ".it-telepathy{font-style:normal;font-variant:small-caps;color:#7A5BC7;}.it-telepathy::before{content:'\\201C'}.it-telepathy::after{content:'\\201D'}";
const styles = [{ id: 'thought', name: 'Thought', key: 'T' }, { id: 'telepathy', name: 'Telepathy', key: 'P' }];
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
  await page.goto('http://127.0.0.1:8768/editor.html');
  await page.waitForTimeout(400);
  await page.evaluate(([doc, css, styles]) => {
    window.__send({ type: 'view', settings: {}, names: [] });
    window.__send({ type: 'inner', styles, css });
    window.__send({ type: 'load', id: 'n1', title: 'The Lamp Goes Out', chapters: [{ id: 'n1', title: 'The Lamp Goes Out', kind: 'chapter', depth: 0, words: 40 }], doc, language: 'en-GB' });
  }, [doc, css, styles]);
  await page.waitForTimeout(700);
  const look = await page.evaluate(() => [...document.querySelectorAll('.ProseMirror span[data-inner]')].map((el) => {
    const cs = getComputedStyle(el);
    return { style: el.dataset.inner, text: el.textContent, italic: cs.fontStyle, variant: cs.fontVariantCaps || cs.fontVariant, color: cs.color,
             before: getComputedStyle(el, '::before').content, after: getComputedStyle(el, '::after').content };
  }));
  console.log(JSON.stringify(look));
  const th = look.find((x) => x.style === 'thought'), tp = look.find((x) => x.style === 'telepathy');
  check(th && th.italic === 'italic', 'a thought is italic');
  check(tp && tp.italic === 'normal' && /small-caps/.test(tp.variant), 'telepathy is upright, in small capitals');
  check(tp && tp.color === 'rgb(122, 91, 199)', 'telepathy has its colour on screen');
  check(tp && tp.before === '"“"' && tp.after === '"”"', 'telepathy has double quotation marks round it');
  await page.screenshot({ path: path.join(S, 'inner-look.png') });

  // Select "the light held" in the third paragraph and mark it with the app's command.
  const select = (text) => page.evaluate((text) => {
    const p = [...document.querySelectorAll('.ProseMirror p')].find((x) => x.textContent.includes(text));
    const tw = document.createTreeWalker(p, NodeFilter.SHOW_TEXT);
    let node = null;
    while (tw.nextNode()) if (tw.currentNode.textContent.includes(text)) { node = tw.currentNode; break; }
    const i = node.textContent.indexOf(text), r = document.createRange();
    r.setStart(node, i); r.setEnd(node, i + text.length);
    const s = getSelection(); s.removeAllRanges(); s.addRange(r);
    document.querySelector('.ProseMirror').focus();
  }, text);
  const saved = async () => {
    await page.evaluate(() => { window.__out = []; window.__send({ type: 'flush' }); });
    await page.waitForTimeout(150);
    return page.evaluate(() => { const c = window.__out.filter((m) => m.type === 'change').pop(); return c ? c.doc : null; });
  };
  const runsWith = (d, style) => {
    const out = [];
    const walk = (n) => { if (n.type === 'text' && (n.marks || []).some((m) => m.type === 'inner' && m.attrs.style === style)) out.push(n.text); (n.content || []).forEach(walk); };
    walk(d || {});
    return out;
  };
  await select('the light held');
  await page.waitForTimeout(150);
  await page.evaluate(() => window.__send({ type: 'command', name: 'markInner', style: 'thought' }));
  await page.waitForTimeout(200);
  let d = await saved();
  check(runsWith(d, 'thought').includes('the light held'), 'Mark as › Thought marks the selection, and it is saved');
  await select('the light held');
  await page.evaluate(() => window.__send({ type: 'command', name: 'markInner', style: '' }));
  await page.waitForTimeout(200);
  d = await saved();
  check(!runsWith(d, 'thought').includes('the light held'), 'Not inner text takes it off');
  // Alt+Shift+P marks it as telepathy; again takes it off.
  await select('The gulls');
  await page.keyboard.press('Alt+Shift+KeyP');
  await page.waitForTimeout(200);
  d = await saved();
  check(runsWith(d, 'telepathy').includes('The gulls'), 'Alt+Shift+P marks it as telepathy');
  await page.screenshot({ path: path.join(S, 'inner-marked.png') });
  await select('The gulls');
  await page.keyboard.press('Alt+Shift+KeyP');
  await page.waitForTimeout(200);
  d = await saved();
  check(!runsWith(d, 'telepathy').includes('The gulls'), 'Alt+Shift+P again takes it off');
  // A letter no style has does nothing.
  await select('The gulls');
  await page.keyboard.press('Alt+Shift+KeyQ');
  await page.waitForTimeout(200);
  d = await saved();
  check(d === null || runsWith(d, 'telepathy').length === 1, 'a letter with no style changes nothing');
  // Converting as it's pasted (0.146): the book's marking (asterisks) becomes a thought; dialogue is left.
  await page.evaluate(([styles, css]) => window.__send({ type: 'inner', styles, css,
    paste: { marking: 'asterisks', style: 'thought', styleName: 'Thought', label: '*asterisks*', dialogueSingle: false } }), [styles, css]);
  await select('the light held');
  await page.evaluate(() => window.__send({ type: 'pastePlain', text: 'Then *not again,* she thought. "Say *please*," he said.' }));
  await page.waitForTimeout(300);
  d = await saved();
  check(runsWith(d, 'thought').includes('not again,'), 'pasted *asterisks* became a thought');
  const plain = (n) => (n.text || '') + (n.content || []).map(plain).join('');
  check(plain(d).includes('"Say *please*," he said.') || plain(d).includes('“Say *please*,” he said.'), 'asterisks inside dialogue were left');
  check(!plain(d).includes('*not again,*'), 'the converted marks were taken out');
  const note = await page.evaluate(() => (document.getElementById('notice') || {}).textContent || document.body.innerText);
  check(/became Thought/.test(note), 'a note says what was converted');
  await b.close();
  srv.close();
  console.log(failed ? failed + ' failed' : 'all passed');
  process.exit(failed ? 1 : 0);
})();

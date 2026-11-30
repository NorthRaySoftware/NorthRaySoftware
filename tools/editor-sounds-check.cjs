// Usage: node tools/editor-sounds-check.cjs  (needs Playwright with Chromium).
// Typing sounds (0.128; recorded since 0.132) in the real editor: counts the sounds started while typing, with a stand-in AudioContext.
// Checks: off makes none; a set makes one per key; held keys, Ctrl shortcuts and arrows make none; the typewriter's
// bell rings once per line; the bell doesn't ring with other sets.
const { chromium } = require('playwright');
const http = require('http'), fs = require('fs'), path = require('path');
const ROOT = path.join(__dirname, '..', 'apps', 'studio', 'web');
const srv = http.createServer((q, r) => {
  const f = path.join(ROOT, decodeURIComponent(q.url.split('?')[0]));
  fs.readFile(f, (e, d) => { if (e) { r.writeHead(404); r.end(); return; }
    const ext = path.extname(f); r.writeHead(200, {'Content-Type': {'.html':'text/html','.js':'text/javascript','.css':'text/css','.json':'application/json'}[ext] || 'application/octet-stream'}); r.end(d); });
}).listen(8768, '127.0.0.1');
let failed = 0;
const check = (ok, what) => { console.log((ok ? 'ok   ' : 'FAIL ') + what); if (!ok) failed++; };
(async () => {
  const b = await chromium.launch();
  const page = await b.newPage({ viewport: { width: 900, height: 600 } });
  await page.addInitScript(() => {
    const ls = [];
    window.chrome = { webview: { postMessage: () => {}, addEventListener: (t, f) => ls.push(f) } };
    window.__send = m => ls.forEach(f => f({ data: m }));
    window.__plays = [];
    // A stand-in for Web Audio that records each sound started (its length tells the bell and return apart).
    class Ctx { constructor() { this.sampleRate = 44100; this.state = 'running'; this.destination = {}; }
      resume() {} createBuffer(c, n) { return { length: n, copyToChannel() {} }; }
      decodeAudioData(b) { return Promise.resolve({ length: Math.floor(b.byteLength / 2) }); }
      createBufferSource() { const s = { buffer: null, playbackRate: { value: 1 }, connect: (g) => g, start: () => window.__plays.push(s.buffer.length) }; return s; }
      createGain() { const g = { gain: { value: 1 }, connect: () => g }; return g; } }
    window.AudioContext = Ctx;
    document.hasFocus = () => true;
  });
  page.on('pageerror', e => { console.log('ERR', e.message); failed++; });
  await page.goto('http://127.0.0.1:8768/editor.html');
  await page.waitForTimeout(300);
  const load = async (settings) => {
    await page.evaluate((settings) => {
      window.__send({ type: 'view', settings, names: [] });
      window.__send({ type: 'load', id: 'n1', title: 'The Lamp Goes Out', chapters: [], doc: { type: 'doc', content: [{ type: 'paragraph', attrs: { style: 'body' } }] }, language: 'en-GB' });
      window.__plays = [];
    }, settings);
    await page.waitForTimeout(900);   // the recordings fetched and decoded
    await page.click('#page .ProseMirror');
    await page.evaluate(() => { window.__plays = []; });
  };
  const plays = () => page.evaluate(() => window.__plays.slice());
  await load({ sound: 'off' });
  await page.keyboard.type('Isla ran.');
  check((await plays()).length === 0, 'off: no sounds');
  await load({ sound: 'mechanical', soundVolume: 0.5 });
  await page.keyboard.type('Isla ran.');
  check((await plays()).length === 9, 'mechanical (recorded): one sound per key (' + (await plays()).length + ')');
  await page.evaluate(() => { window.__plays = []; });
  await page.keyboard.press('Control+z'); await page.keyboard.press('Control+a'); await page.keyboard.press('ArrowLeft');
  check((await plays()).length === 0, 'shortcuts and arrows: no sounds');
  await page.keyboard.down('x'); await page.waitForTimeout(700); await page.keyboard.up('x');   // a held key repeats
  const held = (await plays()).length;
  check(held === 1, 'a held-down key: one sound (' + held + ')');
  await load({ sound: 'typewriter', soundVolume: 0.5 });
  const line = 'The lamp at Harrow Point went out on the first night of the storm and nobody in Saltmarket noticed until the ferry ran aground on the rocks below the Needle at dawn.';
  await page.keyboard.type(line, { delay: 2 });
  await page.waitForTimeout(300);
  let p = await plays();
  const bells = p.filter((n) => n > 44100).length;   // the bell is the only sound over a second
  check(bells >= 1 && bells <= 4, 'typewriter: the bell rings once per wrapped line (' + bells + ' for ' + line.length + ' characters)');
  await page.evaluate(() => { window.__plays = []; });
  await page.keyboard.press('Enter');
  p = await plays();
  check(p.length === 1 && p[0] > 44100 * 0.5, 'typewriter: Enter is the carriage return');
  await load({ sound: 'soft', soundVolume: 0.5 });
  await page.keyboard.type(line, { delay: 2 });
  await page.waitForTimeout(300);
  check((await plays()).every((n) => n < 44100), 'soft: no bell');
  await load({ sound: 'typewriter', soundVolume: 0.5, soundBell: false, soundReturn: false });
  await page.keyboard.type(line, { delay: 2 });
  await page.keyboard.press('Enter');
  await page.waitForTimeout(300);
  check((await plays()).every((n) => n < 44100 * 0.5), 'typewriter with the bell and return off: neither plays');
  await load({ sound: 'soft', soundVolume: 0.5, focus: true, soundFocusOff: true });
  await page.keyboard.type('Isla ran.');
  check((await plays()).length === 0, 'quiet in Focus mode when ticked');
  await load({ sound: 'keyboard', soundVolume: 0.5 });
  await page.keyboard.type('ab');
  check((await plays()).length === 2, 'an old made-in-code set (keyboard) plays the mechanical recordings');
  await load({ sound: 'typewriter', soundVolume: 0.5 });
  await page.click('#viewbtn'); await page.waitForTimeout(200);
  await page.screenshot({ path: (process.argv[2] || '.') + '/sounds-aa.png' });
  await b.close(); srv.close();
  console.log(failed ? failed + ' failed' : 'all passed');
  process.exit(failed ? 1 : 0);
})();


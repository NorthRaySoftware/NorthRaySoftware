// Tests for NorthRay Capture's Stream Deck plug-in: node --test apps/capture/streamdeck/test/
// A fake Stream Deck app (a WebSocket server) and a fake Capture (the control protocol on a local socket) stand in
// for the real ones, so this runs anywhere Node does.
'use strict';
const test = require('node:test');
const assert = require('node:assert');
const net = require('net');
const os = require('os');
const path = require('path');
const fs = require('fs');
const crypto = require('crypto');

const DIR = path.join(__dirname, '..', 'com.northray.capture.sdPlugin');
const ws = require(path.join(DIR, 'bin/lib/ws.js'));
const { Capture } = require(path.join(DIR, 'bin/lib/capture.js'));
const { actionFor, choices, ACTIONS } = require(path.join(DIR, 'bin/lib/actions.js'));
const { run, args } = require(path.join(DIR, 'bin/plugin.js'));

const wait = (ms) => new Promise((r) => setTimeout(r, ms));
async function until(fn, ms = 3000) {
  const end = Date.now() + ms;
  while (Date.now() < end) { if (fn()) return true; await wait(10); }
  return false;
}

// ------------------------------------------------------------ fakes

function fakeDeck() {
  const got = [];
  let client = null;
  const server = net.createServer((sock) => {
    let head = Buffer.alloc(0), open = false;
    const reader = new ws.FrameReader((op, payload) => { if (op === 1) got.push(JSON.parse(payload.toString('utf8'))); });
    sock.on('data', (chunk) => {
      if (open) { reader.feed(chunk); return; }
      head = Buffer.concat([head, chunk]);
      const end = head.indexOf('\r\n\r\n');
      if (end < 0) return;
      const key = head.subarray(0, end).toString().split('\r\n').find((l) => /^sec-websocket-key:/i.test(l)).split(':')[1].trim();
      const accept = crypto.createHash('sha1').update(key + ws.GUID).digest('base64');
      sock.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${accept}\r\n\r\n`);
      open = true;
      client = sock;
      const rest = head.subarray(end + 4);
      if (rest.length) reader.feed(rest);
    });
    sock.on('error', () => {});
  });
  return {
    got,
    listen: () => new Promise((r) => server.listen(0, '127.0.0.1', () => r(server.address().port))),
    send: (obj) => client.write(ws.encodeFrame(JSON.stringify(obj), false)),
    ready: () => !!client,
    close: () => { if (client) client.destroy(); server.close(); },
  };
}

function fakeCapture(file) {
  const asked = [];
  const socks = [];
  const state = {
    scene: 'Gaming', program: 'Gaming', studio: false, streaming: false, recording: false, replay: false, drawing: false, brb: false,
    scenes: ['Gaming', 'Just chatting'], audio: [{ name: 'Mic/Aux', muted: false }], sounds: ['Applause'], sources: ['Camera'],
  };
  const broadcast = () => { for (const s of socks) s.write(JSON.stringify({ event: 'state', state }) + '\n'); };
  const server = net.createServer((sock) => {
    socks.push(sock);
    let buf = '';
    sock.setEncoding('utf8');
    sock.on('data', (t) => {
      buf += t;
      let nl;
      while ((nl = buf.indexOf('\n')) >= 0) {
        const m = JSON.parse(buf.slice(0, nl));
        buf = buf.slice(nl + 1);
        asked.push(m);
        if (m.hello) sock.write(JSON.stringify({ id: m.id, ok: true, app: 'NorthRay Capture', protocol: 1 }) + '\n');
        else if (m.get) sock.write(JSON.stringify({ id: m.id, ok: true, state }) + '\n');
        else if (m.do === 'scene' && !state.scenes.includes(m.target)) sock.write(JSON.stringify({ id: m.id, ok: false, error: 'No such scene.' }) + '\n');
        else {
          if (m.do === 'scene') { state.scene = m.target; state.program = m.target; }
          if (m.do === 'toggle-record') state.recording = !state.recording;
          if (m.do === 'toggle-mute') for (const a of state.audio) if (a.name === m.target) a.muted = !a.muted;
          sock.write(JSON.stringify({ id: m.id, ok: true }) + '\n');
          broadcast();
        }
      }
    });
    sock.on('error', () => {});
  });
  return {
    asked, state, broadcast,
    listen: () => new Promise((r) => server.listen(file, r)),
    close: () => { for (const s of socks) s.destroy(); server.close(); },
  };
}

// ------------------------------------------------------------ the pieces

test('WebSocket accept key matches RFC 6455', () => {
  const accept = crypto.createHash('sha1').update('dGhlIHNhbXBsZSBub25jZQ==' + ws.GUID).digest('base64');
  assert.strictEqual(accept, 's3pPLMBiTxaQ9kYGzzhZRbK+xOo=');
});

test('frames: masked and unmasked, every length size, split anywhere', () => {
  for (const len of [0, 5, 125, 126, 200, 65535, 65536, 70000]) {
    const text = 'é'.repeat(Math.floor(len / 2)) + 'x'.repeat(len % 2);
    for (const mask of [true, false]) {
      const frame = ws.encodeFrame(text, mask);
      const got = [];
      const r = new ws.FrameReader((op, p, fin) => got.push([op, p.toString('utf8'), fin]));
      for (let i = 0; i < frame.length; i += 977) r.feed(frame.subarray(i, i + 977));
      assert.deepStrictEqual(got, [[1, text, true]]);
    }
  }
  const r = new ws.FrameReader(() => {}, 1000);
  assert.throws(() => r.feed(ws.encodeFrame('x'.repeat(2000), false)), /too large/);
});

test('actions: every key has a hotkey action Capture knows; states follow Capture', () => {
  const known = ['scene', 'toggle-stream', 'toggle-record', 'toggle-mute', 'play-sound', 'stop-sounds', 'marker', 'transition', 'toggle-source',
    'brb', 'writing-part', 'save-replay', 'toggle-replay', 'toggle-draw', 'clear-drawing'];
  for (const a of Object.values(ACTIONS)) assert.ok(known.includes(a.do), a.do);
  assert.strictEqual(actionFor('com.example.scene'), null);
  assert.strictEqual(actionFor('com.northray.capture.nothing'), null);
  assert.strictEqual(actionFor('com.northray.capture.constructor'), null);
  assert.strictEqual(actionFor('com.northray.capture.__proto__'), null);
  const s = { scene: 'B', program: 'A', studio: false, recording: true, audio: [{ name: 'Mic', muted: true }], scenes: ['A', 'B'] };
  assert.strictEqual(actionFor('com.northray.capture.scene').on(s, 'A'), true);   // lit for the live scene
  assert.strictEqual(actionFor('com.northray.capture.scene').on({ ...s, studio: true }, 'B'), true);   // the preview in studio mode
  assert.strictEqual(actionFor('com.northray.capture.record').on(s), true);
  assert.strictEqual(actionFor('com.northray.capture.mute').on(s, 'Mic'), true);
  assert.deepStrictEqual(choices(s, 'audio'), ['Mic']);
  assert.deepStrictEqual(choices(s, 'scenes'), ['A', 'B']);
  assert.deepStrictEqual(choices(null, 'scenes'), []);
});

test('arguments from the Stream Deck app', () => {
  assert.deepStrictEqual(args(['-port', '28196', '-pluginUUID', 'abc', '-registerEvent', 'registerPlugin', '-info', '{}']),
    { port: '28196', pluginUUID: 'abc', registerEvent: 'registerPlugin', info: '{}' });
});

test('the manifest names files that are there, and the version is Capture\'s', () => {
  const m = JSON.parse(fs.readFileSync(path.join(DIR, 'manifest.json'), 'utf8'));
  const version = fs.readFileSync(path.join(__dirname, '../../VERSION'), 'utf8').trim();
  assert.strictEqual(m.Version, version + '.0');
  assert.ok(fs.existsSync(path.join(DIR, m.CodePath)));
  assert.ok(fs.existsSync(path.join(DIR, m.Icon + '.png')) && fs.existsSync(path.join(DIR, m.Icon + '@2x.png')));
  assert.ok(fs.existsSync(path.join(DIR, m.CategoryIcon + '.svg')));
  for (const a of m.Actions) {
    assert.ok(actionFor(a.UUID), a.UUID);
    assert.ok(fs.existsSync(path.join(DIR, a.Icon + '.svg')), a.Icon);
    for (const s of a.States) assert.ok(fs.existsSync(path.join(DIR, s.Image + '.svg')), s.Image);
    assert.strictEqual(a.States.length, actionFor(a.UUID).on ? 2 : 1, a.UUID);
    assert.ok(fs.existsSync(path.join(DIR, a.PropertyInspectorPath)));
  }
});

// ------------------------------------------------------------ the whole plug-in

test('the plug-in between a Stream Deck and Capture', async () => {
  const file = path.join(os.tmpdir(), `nrcap-${process.pid}.sock`);
  try { fs.unlinkSync(file); } catch (e) { /* none */ }
  const deck = fakeDeck();
  const port = await deck.listen();
  const plugin = run(['-port', String(port), '-pluginUUID', 'PLUGIN', '-registerEvent', 'registerPlugin', '-info', '{}'], new Capture(file, 100));
  try {
    assert.ok(await until(() => deck.got.some((m) => m.event === 'registerPlugin' && m.uuid === 'PLUGIN')));
    // Keys appear before Capture is running.
    deck.send({ event: 'willAppear', action: 'com.northray.capture.scene', context: 'k1', payload: { settings: { target: 'Just chatting' } } });
    deck.send({ event: 'willAppear', action: 'com.northray.capture.record', context: 'k2', payload: { settings: {} } });
    deck.send({ event: 'willAppear', action: 'com.northray.capture.mute', context: 'k3', payload: { settings: { target: 'Mic/Aux' } } });
    assert.ok(await until(() => deck.got.some((m) => m.event === 'setTitle' && m.context === 'k1' && m.payload.title === 'Just chatting')));
    // Pressed with Capture away: an alert, nothing else.
    deck.send({ event: 'keyDown', action: 'com.northray.capture.record', context: 'k2', payload: { settings: {} } });
    assert.ok(await until(() => deck.got.some((m) => m.event === 'showAlert' && m.context === 'k2')));
    // Capture starts: the plug-in finds it and the keys show its state.
    const cap = fakeCapture(file);
    await cap.listen();
    assert.ok(await until(() => cap.asked.some((m) => m.hello === 'NorthRay Stream Deck')));
    assert.ok(await until(() => deck.got.some((m) => m.event === 'setState' && m.context === 'k1' && m.payload.state === 0)));
    // A scene key switches the scene and lights up.
    deck.got.length = 0;
    deck.send({ event: 'keyDown', action: 'com.northray.capture.scene', context: 'k1', payload: { settings: { target: 'Just chatting' } } });
    assert.ok(await until(() => cap.asked.some((m) => m.do === 'scene' && m.target === 'Just chatting')));
    assert.ok(await until(() => deck.got.some((m) => m.event === 'setState' && m.context === 'k1' && m.payload.state === 1)));
    // Record and mute keys follow along.
    deck.send({ event: 'keyDown', action: 'com.northray.capture.record', context: 'k2', payload: { settings: {} } });
    assert.ok(await until(() => deck.got.some((m) => m.event === 'setState' && m.context === 'k2' && m.payload.state === 1)));
    deck.send({ event: 'keyDown', action: 'com.northray.capture.mute', context: 'k3', payload: { settings: { target: 'Mic/Aux' } } });
    assert.ok(await until(() => deck.got.some((m) => m.event === 'setState' && m.context === 'k3' && m.payload.state === 1)));
    // A scene that isn't there: Capture says no, the key shows an alert.
    deck.got.length = 0;
    deck.send({ event: 'keyDown', action: 'com.northray.capture.scene', context: 'k1', payload: { settings: { target: 'Gone' } } });
    assert.ok(await until(() => deck.got.some((m) => m.event === 'showAlert' && m.context === 'k1')));
    // A key without a choice yet: an alert, and nothing sent to Capture.
    const before = cap.asked.length;
    deck.send({ event: 'willAppear', action: 'com.northray.capture.sound', context: 'k4', payload: { settings: {} } });
    deck.send({ event: 'keyDown', action: 'com.northray.capture.sound', context: 'k4', payload: { settings: {} } });
    assert.ok(await until(() => deck.got.some((m) => m.event === 'showAlert' && m.context === 'k4')));
    assert.strictEqual(cap.asked.length, before);
    // The settings page gets Capture's names, and choosing one saves it.
    deck.send({ event: 'propertyInspectorDidAppear', action: 'com.northray.capture.sound', context: 'k4' });
    assert.ok(await until(() => deck.got.some((m) => m.event === 'sendToPropertyInspector' && m.context === 'k4' && m.payload.connected &&
      m.payload.list.includes('Applause'))));
    deck.send({ event: 'sendToPlugin', action: 'com.northray.capture.sound', context: 'k4', payload: { target: 'Applause' } });
    assert.ok(await until(() => deck.got.some((m) => m.event === 'setSettings' && m.context === 'k4' && m.payload.target === 'Applause')));
    // A one-state key says it worked.
    deck.send({ event: 'keyDown', action: 'com.northray.capture.sound', context: 'k4', payload: { settings: { target: 'Applause' } } });
    assert.ok(await until(() => deck.got.some((m) => m.event === 'showOk' && m.context === 'k4')));
    // Capture closes: the settings page hears it, and the plug-in waits for it to come back.
    cap.close();
    assert.ok(await until(() => deck.got.some((m) => m.event === 'sendToPropertyInspector' && m.context === 'k4' && !m.payload.connected)));
    const cap2 = fakeCapture(file);
    try { fs.unlinkSync(file); } catch (e) { /* gone */ }
    await cap2.listen();
    assert.ok(await until(() => cap2.asked.some((m) => m.get === 'state')));
    cap2.close();
  } finally {
    plugin.capture.stop();
    deck.close();
    try { fs.unlinkSync(file); } catch (e) { /* gone */ }
  }
});

// NorthRay Capture's Stream Deck plug-in (Capture 0.34). Started by the Stream Deck app with
//   -port <n> -pluginUUID <id> -registerEvent <event> -info <json>
// It talks to the Stream Deck app over a WebSocket on 127.0.0.1 and to Capture over Capture's control pipe, which
// the person turns on in Capture (Settings › Hotkeys › Stream Deck and other apps). No packages, no network.
'use strict';
const ws = require('./lib/ws');
const { Capture } = require('./lib/capture');
const { actionFor, choices } = require('./lib/actions');

function args(argv) {
  const out = {};
  for (let i = 0; i < argv.length - 1; i++) if (argv[i].startsWith('-')) out[argv[i].replace(/^-+/, '')] = argv[i + 1];
  return out;
}

function run(argv = process.argv.slice(2), capture = new Capture()) {
  const a = args(argv);
  const port = Number(a.port);
  if (!port || !a.pluginUUID || !a.registerEvent) {
    console.error('Started without the Stream Deck app\'s arguments.');
    return null;
  }
  const deck = ws.connect(port);
  const keys = new Map();   // context → { uuid, settings, inspector }
  const send = (obj) => deck.send(JSON.stringify(obj));

  const render = (context) => {
    const k = keys.get(context);
    if (!k) return;
    const action = actionFor(k.uuid);
    if (!action) return;
    const s = capture.state;
    if (action.on) send({ event: 'setState', context, payload: { state: s && action.on(s, k.settings.target) ? 1 : 0 } });
    if (action.target) send({ event: 'setTitle', context, payload: { title: k.settings.target || '', target: 0 } });
  };
  const tellInspector = (context) => {
    const k = keys.get(context);
    if (!k || !k.inspector) return;
    const action = actionFor(k.uuid);
    send({
      event: 'sendToPropertyInspector', action: k.uuid, context,
      payload: { connected: capture.connected, list: action && action.target ? choices(capture.state, action.target) : [], target: k.settings.target || '' },
    });
  };
  const renderAll = () => { for (const c of keys.keys()) { render(c); tellInspector(c); } };

  capture.on('state', renderAll);
  capture.on('connection', renderAll);

  deck.on('open', () => send({ event: a.registerEvent, uuid: a.pluginUUID }));
  deck.on('message', async (text) => {
    let m;
    try { m = JSON.parse(text); } catch (e) { return; }
    const { event, context } = m;
    const settings = (m.payload && m.payload.settings) || {};
    switch (event) {
      case 'willAppear':
        keys.set(context, { uuid: m.action, settings, inspector: false });
        render(context);
        break;
      case 'willDisappear':
        keys.delete(context);
        break;
      case 'didReceiveSettings':
        if (keys.has(context)) { keys.get(context).settings = settings; render(context); }
        break;
      case 'propertyInspectorDidAppear':
        if (keys.has(context)) { keys.get(context).inspector = true; tellInspector(context); }
        break;
      case 'propertyInspectorDidDisappear':
        if (keys.has(context)) keys.get(context).inspector = false;
        break;
      case 'sendToPlugin': {
        // The settings page chose a name.
        const k = keys.get(context);
        if (k && m.payload && typeof m.payload.target === 'string') {
          k.settings = { ...k.settings, target: m.payload.target.slice(0, 200) };
          send({ event: 'setSettings', context, payload: k.settings });
          render(context);
        }
        break;
      }
      case 'keyDown': {
        const action = actionFor(m.action);
        if (!action) break;
        if (action.target && !settings.target) { send({ event: 'showAlert', context }); break; }
        const r = await capture.do(action.do, action.target ? settings.target : undefined);
        if (!r.ok) send({ event: 'showAlert', context });
        else if (!action.on) send({ event: 'showOk', context });
        break;
      }
      default:
        break;
    }
  });
  deck.on('close', () => { capture.stop(); if (require.main === module) process.exit(0); });
  capture.start();
  return { deck, capture, keys };
}

if (require.main === module) run();
module.exports = { run, args };

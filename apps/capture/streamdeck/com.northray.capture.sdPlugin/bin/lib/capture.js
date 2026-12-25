// The line-of-JSON connection to NorthRay Capture's control pipe (see apps/capture/core/include/ncap/control.hpp).
// Keeps trying to connect every two seconds while Capture isn't running or the connection is off in Capture.
'use strict';
const net = require('net');
const { EventEmitter } = require('events');

const PIPE = '\\\\.\\pipe\\NorthRayCapture.control';

class Capture extends EventEmitter {
  constructor(path = process.env.NORTHRAY_CAPTURE_PIPE || PIPE, retryMs = 2000) {
    super();
    this.path = path;
    this.retryMs = retryMs;
    this.sock = null;
    this.connected = false;
    this.state = null;
    this.nextId = 1;
    this.waiting = new Map();
    this.stopped = false;
    this.buf = '';
  }

  start() { this.stopped = false; this.open(); }

  stop() {
    this.stopped = true;
    clearTimeout(this.timer);
    if (this.sock) this.sock.destroy();
  }

  open() {
    if (this.stopped) return;
    const sock = net.connect(this.path);
    this.sock = sock;
    this.buf = '';
    sock.setEncoding('utf8');
    sock.on('connect', () => {
      this.connected = true;
      this.request({ hello: 'NorthRay Stream Deck', version: 1 });
      this.request({ get: 'state' }).then((r) => { if (r.ok && r.state) this.setState(r.state); });
      this.emit('connection', true);
    });
    sock.on('data', (text) => {
      this.buf += text;
      if (this.buf.length > 1024 * 1024) { sock.destroy(); return; }
      let nl;
      while ((nl = this.buf.indexOf('\n')) >= 0) {
        const line = this.buf.slice(0, nl).trim();
        this.buf = this.buf.slice(nl + 1);
        if (line) this.line(line);
      }
    });
    sock.on('error', () => {});
    sock.on('close', () => {
      const was = this.connected;
      this.connected = false;
      this.sock = null;
      for (const [, w] of this.waiting) w({ ok: false, error: 'Capture closed the connection.' });
      this.waiting.clear();
      if (was) { this.state = null; this.emit('connection', false); }
      if (!this.stopped) this.timer = setTimeout(() => this.open(), this.retryMs);
    });
  }

  line(text) {
    let msg;
    try { msg = JSON.parse(text); } catch (e) { return; }
    if (msg && msg.event === 'state' && msg.state) { this.setState(msg.state); return; }
    if (msg && typeof msg.id === 'number' && this.waiting.has(msg.id)) {
      const w = this.waiting.get(msg.id);
      this.waiting.delete(msg.id);
      w(msg);
    }
  }

  setState(s) { this.state = s; this.emit('state', s); }

  // Resolves with Capture's reply, or { ok: false, error } when it isn't there or doesn't answer in 5 s.
  request(obj) {
    return new Promise((resolve) => {
      if (!this.connected || !this.sock) { resolve({ ok: false, error: 'Capture isn\'t connected.' }); return; }
      const id = this.nextId++;
      const t = setTimeout(() => { this.waiting.delete(id); resolve({ ok: false, error: 'Capture didn\'t answer.' }); }, 5000);
      this.waiting.set(id, (r) => { clearTimeout(t); resolve(r); });
      this.sock.write(JSON.stringify({ id, ...obj }) + '\n');
    });
  }

  do(action, target) { return this.request(target ? { do: action, target } : { do: action }); }
}

module.exports = { Capture, PIPE };

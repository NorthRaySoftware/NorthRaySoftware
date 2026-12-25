// A small WebSocket client (RFC 6455) for talking to the Stream Deck app on 127.0.0.1, so the plug-in needs no
// packages. Text frames only; pings are answered; fragmented messages are joined.
'use strict';
const net = require('net');
const crypto = require('crypto');
const { EventEmitter } = require('events');

const GUID = '258EAFA5-E914-47DA-95CA-C5AB0DC85B11';

// One frame. Clients mask what they send (mask = true); servers don't.
function encodeFrame(text, mask, opcode = 0x1) {
  const payload = Buffer.from(text, 'utf8');
  const len = payload.length;
  let head;
  if (len < 126) {
    head = Buffer.alloc(2);
    head[1] = len;
  } else if (len < 65536) {
    head = Buffer.alloc(4);
    head[1] = 126;
    head.writeUInt16BE(len, 2);
  } else {
    head = Buffer.alloc(10);
    head[1] = 127;
    head.writeBigUInt64BE(BigInt(len), 2);
  }
  head[0] = 0x80 | opcode;
  if (!mask) return Buffer.concat([head, payload]);
  head[1] |= 0x80;
  const key = crypto.randomBytes(4);
  const body = Buffer.alloc(len);
  for (let i = 0; i < len; i++) body[i] = payload[i] ^ key[i & 3];
  return Buffer.concat([head, key, body]);
}

// Splits incoming bytes into frames: calls onFrame(opcode, payloadBuffer, fin).
class FrameReader {
  constructor(onFrame, maxSize = 4 * 1024 * 1024) {
    this.buf = Buffer.alloc(0);
    this.onFrame = onFrame;
    this.maxSize = maxSize;
  }
  feed(chunk) {
    this.buf = Buffer.concat([this.buf, chunk]);
    for (;;) {
      if (this.buf.length < 2) return;
      const fin = (this.buf[0] & 0x80) !== 0;
      const opcode = this.buf[0] & 0x0f;
      const masked = (this.buf[1] & 0x80) !== 0;
      let len = this.buf[1] & 0x7f;
      let at = 2;
      if (len === 126) {
        if (this.buf.length < 4) return;
        len = this.buf.readUInt16BE(2);
        at = 4;
      } else if (len === 127) {
        if (this.buf.length < 10) return;
        const big = this.buf.readBigUInt64BE(2);
        if (big > BigInt(this.maxSize)) throw new Error('frame too large');
        len = Number(big);
        at = 10;
      }
      if (len > this.maxSize) throw new Error('frame too large');
      const keyAt = at;
      if (masked) at += 4;
      if (this.buf.length < at + len) return;
      let payload = this.buf.subarray(at, at + len);
      if (masked) {
        const key = this.buf.subarray(keyAt, keyAt + 4);
        const out = Buffer.alloc(len);
        for (let i = 0; i < len; i++) out[i] = payload[i] ^ key[i & 3];
        payload = out;
      } else {
        payload = Buffer.from(payload);
      }
      this.buf = this.buf.subarray(at + len);
      this.onFrame(opcode, payload, fin);
    }
  }
}

// connect(port) → an EventEmitter with send(text) and close(); events 'open', 'message' (text), 'close'.
function connect(port, host = '127.0.0.1') {
  const ev = new EventEmitter();
  const sock = net.connect(port, host);
  const key = crypto.randomBytes(16).toString('base64');
  const expect = crypto.createHash('sha1').update(key + GUID).digest('base64');
  let open = false;
  let head = Buffer.alloc(0);
  let parts = [];
  const reader = new FrameReader((op, payload, fin) => {
    if (op === 0x8) { sock.end(); return; }
    if (op === 0x9) { sock.write(encodeFrame(payload.toString('utf8'), true, 0xA)); return; }
    if (op === 0xA) return;
    if (op === 0x1 || op === 0x0) {
      parts.push(payload);
      if (fin) {
        const text = Buffer.concat(parts).toString('utf8');
        parts = [];
        ev.emit('message', text);
      }
    }
  });
  sock.on('connect', () => {
    sock.write(`GET / HTTP/1.1\r\nHost: ${host}:${port}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n` +
      `Sec-WebSocket-Key: ${key}\r\nSec-WebSocket-Version: 13\r\n\r\n`);
  });
  sock.on('data', (chunk) => {
    if (open) {
      try { reader.feed(chunk); } catch (e) { sock.destroy(); }
      return;
    }
    head = Buffer.concat([head, chunk]);
    const end = head.indexOf('\r\n\r\n');
    if (end < 0) { if (head.length > 16384) sock.destroy(); return; }
    const lines = head.subarray(0, end).toString('latin1').split('\r\n');
    const accept = lines.find((l) => /^sec-websocket-accept:/i.test(l));
    if (!/^HTTP\/1\.1 101/.test(lines[0]) || !accept || accept.split(':')[1].trim() !== expect) {
      sock.destroy();
      return;
    }
    open = true;
    ev.emit('open');
    const rest = head.subarray(end + 4);
    if (rest.length) { try { reader.feed(rest); } catch (e) { sock.destroy(); } }
  });
  sock.on('error', () => {});
  sock.on('close', () => { open = false; ev.emit('close'); });
  ev.send = (text) => { if (open) sock.write(encodeFrame(text, true)); };
  ev.close = () => sock.end();
  return ev;
}

module.exports = { connect, encodeFrame, FrameReader, GUID };

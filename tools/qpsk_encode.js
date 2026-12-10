// QPSK audio update encoder: a port of stm_audio_bootloader/qpsk/encoder.py
// (with audio_stream_writer.py) for machines without Python 2 + numpy. Same
// signal, sample for sample, for the STM32F1 target (1 KB pages, 60 ms
// pause after each page). Check the output with test_host/wav_decode_test.
//
//   node tools/qpsk_encode.js [-s 48000] [-b 12000] [-c 6000] [-p 256]
//       -o out.wav in.bin
const fs = require('fs');
const zlib = require('zlib');

function parseArgs(argv) {
  const o = { s: 48000, b: 12000, c: 6000, p: 256, o: null, input: null };
  for (let i = 0; i < argv.length; ++i) {
    const a = argv[i];
    if (a === '-s' || a === '-b' || a === '-c' || a === '-p') {
      o[a[1]] = parseInt(argv[++i], 10);
    } else if (a === '-o') {
      o.o = argv[++i];
    } else {
      o.input = a;
    }
  }
  if (!o.input) {
    throw new Error('usage: qpsk_encode.js [-s sr] [-b baud] [-c carrier] [-p packet] -o out.wav in.bin');
  }
  if (!o.o) o.o = o.input.replace(/\.bin$/, '') + '.wav';
  return o;
}

function crc32(buf) {
  if (zlib.crc32) return zlib.crc32(buf) >>> 0;
  let crc = 0xffffffff;
  for (const byte of buf) {
    crc ^= byte;
    for (let k = 0; k < 8; ++k) crc = (crc >>> 1) ^ (0xedb88320 & -(crc & 1));
  }
  return (crc ^ 0xffffffff) >>> 0;
}

class QpskEncoder {
  constructor(sr, carrier, br, packetSize) {
    if (sr % carrier || sr % br) throw new Error('rates must divide the sample rate');
    this.sr = sr;
    this.br = br;
    this.carrier = carrier;
    this.packetSize = packetSize;
    this.sampleIndex = 0;
    this.chunks = [];
  }

  // Appends samples, quantized as numpy does (scale 32767, truncate).
  emit(floats) {
    const out = new Int16Array(floats.length);
    for (let i = 0; i < floats.length; ++i) {
      let v = Math.max(-1, Math.min(1, floats[i]));
      out[i] = Math.trunc(v * 32767);
    }
    this.chunks.push(Buffer.from(out.buffer));
  }

  encode(symbols) {
    const ratio = this.sr / this.br * 2;
    const n = symbols.length * ratio;
    const out = new Float64Array(n);
    const s2 = Math.sqrt(2.0);
    for (let i = 0; i < n; ++i) {
      const sym = symbols[Math.floor(i / ratio)];
      const q = (2 * (sym % 2) - 1) / s2;
      const iq = (2 * Math.floor(sym / 2) - 1) / s2;
      const t = (i + this.sampleIndex) / this.sr;
      const phase = 2 * Math.PI * this.carrier * t;
      out[i] = q * Math.sin(phase) + iq * Math.cos(phase);
    }
    this.sampleIndex += n;
    this.emit(out);
  }

  blank(duration) {
    const n = Math.floor(duration * this.br / 8) * 4;
    this.encode(new Array(n).fill(0));
  }

  packet(data) {
    const padded = Buffer.alloc(this.packetSize, 0xff);
    data.copy(padded);
    const crc = crc32(padded);
    const bytes = [0, 0, 0, 0, 0, 0, 0, 0, 0x99, 0x99, 0x99, 0x99,
                   0xcc, 0xcc, 0xcc, 0xcc, ...padded,
                   crc >>> 24, (crc >>> 16) & 0xff, (crc >>> 8) & 0xff, crc & 0xff];
    const symbols = [];
    for (const b of bytes) {
      symbols.push((b >> 6) & 3, (b >> 4) & 3, (b >> 2) & 3, b & 3);
    }
    this.encode(symbols);
  }

  code(data, pageSize, pause) {
    const tail = data.length % pageSize ? pageSize - data.length % pageSize : 0;
    const all = Buffer.concat([data, Buffer.alloc(tail, 0xff)]);
    let written = 0;
    for (let offset = 0; offset < all.length; offset += this.packetSize) {
      this.packet(all.subarray(offset, offset + this.packetSize));
      if (++written === pageSize / this.packetSize) {
        this.blank(pause);
        written = 0;
      }
    }
  }
}

function wavHeader(numBytes, sr) {
  const h = Buffer.alloc(44);
  h.write('RIFF', 0);
  h.writeUInt32LE(4 + 8 + 16 + 8 + numBytes, 4);
  h.write('WAVEfmt ', 8);
  h.writeUInt32LE(16, 16);
  h.writeUInt16LE(1, 20);  // PCM
  h.writeUInt16LE(1, 22);  // mono
  h.writeUInt32LE(sr, 24);
  h.writeUInt32LE(sr * 2, 28);
  h.writeUInt16LE(2, 32);
  h.writeUInt16LE(16, 34);
  h.write('data', 36);
  h.writeUInt32LE(numBytes, 40);
  return h;
}

const o = parseArgs(process.argv.slice(2));
const enc = new QpskEncoder(o.s, o.c, o.b, o.p);
enc.emit(new Float64Array(o.s));  // 1 s of silence
enc.blank(1.0);
enc.code(fs.readFileSync(o.input), 1024, 0.06);
enc.blank(1.0);
const body = Buffer.concat(enc.chunks);
fs.writeFileSync(o.o, Buffer.concat([wavHeader(body.length, o.s), body]));
console.log(`wrote ${o.o} (${(body.length / 2 / o.s).toFixed(1)} s)`);

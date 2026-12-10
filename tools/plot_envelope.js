// Interactive envelope explorer: FINE, JITR, ASYM, VCA depth and FLT, with
// times in ms. The envelope runs the firmware's own integer maths (a port of
// braids/envelope.h, envelope_morph.h, asym.h (AMOD/ASYM) and the VCA gain
// in braids.cc), with
// the tables and states read from the source, and is checked sample for
// sample against test_host/morph_test's output before the page is written.
//
//   test_host/morph_test test_host/envelopes.csv test_host/asym.csv test_host/amod.csv
//   node tools/plot_envelope.js firmware/step9/envelope.html
const fs = require('fs');

const out = process.argv[2] || 'firmware/step9/envelope.html';

// --- Tables and states from the source ------------------------------------
function cArray(src, name) {
  const start = src.indexOf(name + '[] = {');
  if (start < 0) throw new Error('missing ' + name);
  const body = src.slice(src.indexOf('{', start) + 1, src.indexOf('};', start));
  return body.replace(/\/\/.*$/gm, '').match(/-?\d+/g).map(Number);
}
const resources = fs.readFileSync('braids/resources.cc', 'utf8');
const LUT_EXPO = cArray(resources, 'lut_env_expo');
const LUT_INC = cArray(resources, 'lut_env_portamento_increments');
const WAV_SINE = cArray(resources, 'wav_sine');
const morphSrc = fs.readFileSync('braids/envelope_morph.h', 'utf8');
const KNOTS = (() => {
  const a = morphSrc.indexOf('kEnvelopeKnots[kNumEnvelopeKnots] = {');
  const body = morphSrc.slice(a, morphSrc.indexOf('};', a));
  const rows = [...body.matchAll(/\{\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)\s*\}/g)];
  return rows.map(r => r.slice(1).map(Number));
})();
if (KNOTS.length !== 9 || LUT_EXPO.length !== 257 || LUT_INC.length < 128 || WAV_SINE.length < 257) {
  throw new Error('unexpected table sizes');
}
const STATES = ['STRIKE', 'DRUM', 'PLUCK', 'RING', 'BOW', 'SWELL', 'PAD', 'BREATH', 'REVERSE'];

// --- The engine (runs in Node for the check and in the page) --------------
// Integer maths as in the firmware: sh() is an arithmetic shift that is
// exact beyond 32 bits, u32() wraps like a uint32_t.
const ENGINE = String.raw`
const sh = (x, k) => Math.floor(x / Math.pow(2, k));
const u32 = x => ((x % 4294967296) + 4294967296) % 4294967296;
function interp824(t, phase) {
  const i = Math.floor(phase / 16777216);
  const frac = sh(phase, 8) & 0xffff;
  return t[i] + sh((t[i + 1] - t[i]) * frac, 16);
}
function shape(phase, curve) {
  const linear = sh(phase, 16);
  let bent, amount;
  if (curve >= 0) { bent = interp824(LUT_EXPO, phase); amount = curve; }
  else { bent = 65535 - interp824(LUT_EXPO, u32(4294967295 - phase)); amount = -curve; }
  return (linear + sh((bent - linear) * amount, 6)) & 0xffff;
}
function scurve(x) {
  const x2 = sh(x * x, 16), x3 = sh(x2 * x, 16);
  return Math.max(0, Math.min(65535, 3 * x2 - 2 * x3));
}
function increment(i88) {
  i88 = Math.max(0, Math.min(127 << 8, i88));
  const i = i88 >> 8, frac = i88 & 0xff;
  if (i === 127) return LUT_INC[127];
  const a = LUT_INC[i], b = LUT_INC[i + 1];
  return a - sh(a - b, 8) * frac;
}
function morph(position) {
  const scaled = position * 8;
  let index = Math.floor(scaled / 65536);
  let frac = Math.floor(scaled / 256) & 0xff;
  if (index >= 8) { index = 7; frac = 256; }
  const a = KNOTS[index], b = KNOTS[index + 1];
  const lerp8 = (x, y) => x + sh((y - x) * frac, 8);
  let bump = frac < 192 ? Math.floor(frac * 255 / 192) : Math.floor((256 - frac) * 255 / 64);
  if (bump > 255) bump = 255;
  return {
    attack: (a[0] << 8) + (b[0] - a[0]) * frac,
    decay: (a[1] << 8) + (b[1] - a[1]) * frac,
    attack_curve: lerp8(a[2], b[2]), decay_curve: lerp8(a[3], b[3]),
    attack_s: lerp8(a[4], b[4]), punch: lerp8(a[5], b[5]),
    jitter_zone: 128 + ((bump * 127) >> 8),
    index, frac,
  };
}
class Envelope {
  constructor() {
    this.segment = 2; this.value = 0; this.a = 0; this.phase = 0; this.level = 65535;
    this.rng = 0x2a2a2a2a; this.ja = 0; this.jd = 0; this.jp = 0;
    this.bdepth = 0; this.blength = 1; this.btime = 0; this.jitter = 0;
  }
  update(m, jitter) { this.m = m; this.jitter = jitter; }
  random() { this.rng = (Math.imul(this.rng, 1664525) + 1013904223) >>> 0; return this.rng >>> 16; }
  trigger() {
    const j = this.jitter;
    const rl = this.random(), ra0 = this.random() - 32768, rd0 = this.random() - 32768;
    const rp0 = this.random() - 32768, rb = this.random();
    this.level = 65535 - sh(sh(rl * (j >> 1), 16) * 19661, 15);
    const ra = sh(ra0 * (j >> 4), 12), rd = sh(rd0 * (j >> 4), 12), rp = sh(rp0 * (j >> 4), 12);
    this.ja = sh(ra * 5, 6); this.jd = sh(rd * 3, 6); this.jp = sh(rp, 9);
    const depth = sh(rb * (j >> 1), 16);
    this.bdepth = depth > 4096 ? depth : 0;
    this.blength = 12 + sh((rb & 0xff) * 28, 8);
    this.btime = 0;
    this.a = this.value; this.segment = 0; this.phase = 0;
  }
  render() {
    const m = this.m;
    if (this.segment === 2) { this.value = 0; return 0; }
    if (this.segment === 0) {
      const inc = increment(m.attack + this.ja);
      this.phase = u32(this.phase + inc);
      if (this.phase < inc) { this.segment = 1; this.phase = 0; this.value = this.level; return this.value; }
      let s = shape(this.phase, m.attack_curve);
      if (m.attack_s) s += sh((scurve(sh(this.phase, 16)) - s) * m.attack_s, 6);
      s = u32(s);
      this.value = (this.a + sh((this.level - this.a) * sh(s, 1), 15)) & 0xffff;
      return this.value;
    }
    const inc = increment(m.decay + this.jd);
    this.phase = u32(this.phase + inc);
    if (this.phase < inc) { this.segment = 2; this.value = 0; return 0; }
    let body = 65535 - shape(this.phase, m.decay_curve);
    const punch = Math.max(0, Math.min(230, m.punch + this.jp));
    if (punch) {
      const fp = this.phase >= 536870912 ? 4294967295 : this.phase * 8;
      const fast = 65535 - shape(fp, 64);
      const gain = ((255 - punch) << 8) + sh(punch * fast, 8);
      body = sh(body * gain, 16);
    }
    let v = sh(body * this.level, 16);
    if (this.bdepth && this.btime < this.blength) {
      const x = Math.floor((this.btime << 8) / this.blength);
      const dip = sh(x * (256 - x), 6);
      v = sh(v * (65536 - sh(this.bdepth * dip, 8)), 16);
      ++this.btime;
    }
    this.value = v & 0xffff;
    return this.value;
  }
}
function vcaGain(y, depth) {
  if (!depth) return 65535;
  return 65535 - Math.trunc((65535 - y) * depth / 15);
}
const ENV_DELAY_MAX = 100;  // blocks: 25 ms
class EnvelopeDelay {
  constructor() { this.line = new Array(32).fill(0); this.clock = 0; this.smooth = 0; this.hold = 0; }
  process(value, delay) {
    const now = this.clock++;
    if ((now & 3) === 0) this.line[(now >> 2) & 31] = value;
    if (delay <= 0) { this.smooth = value; this.hold = 0; return value; }
    if (now < delay) { this.smooth = 0; this.hold = 0; return 0; }
    const t = now - delay, k = t >> 2;
    const a = this.line[k & 31];
    let b, span = 4;
    if (((k + 1) << 2) <= now) b = this.line[(k + 1) & 31];
    else { b = value; span = now - (k << 2); }
    const delayed = a + Math.trunc((b - a) * (t & 3) / span);
    if (delayed > this.hold) this.hold = delayed;
    const divisor = 1 + Math.trunc(delay / 5);
    this.smooth += Math.trunc((this.hold - this.smooth) / divisor);
    if (this.smooth + (this.hold >> 6) + divisor >= this.hold) this.hold = delayed;
    return this.smooth;
  }
}
function filterCurve(y, asym) {
  const p = sh(y * (65535 - y), 16);
  const term = Math.trunc(sh(p * (2 * y - 65535), 16) * asym / 15);
  return Math.max(0, Math.min(65535, y + term));
}
const AMODES = ['LAG', 'SPLT', 'WOBL', 'SLOW', 'FLUT', 'FOLD', 'STEP', 'INVR', 'BALL'];
class AsymShaper {
  constructor() { this.delay = new EnvelopeDelay(); this.phase = 0; this.slow = 0; this.stepv = 0; }
  trigger() { this.phase = 1073741824; }
  process(y, a, mode) {
    const lagged = this.delay.process(y, mode === 0 ? Math.trunc(a * ENV_DELAY_MAX / 15) : 0);
    let v = y, f = y;
    const sine = () => interp824(WAV_SINE, this.phase);
    if (mode === 0) {
      f = filterCurve(lagged, a);
    } else if (mode === 1) {
      const bend = Math.trunc(sh(y * (65535 - y), 16) * a / 30);
      const floor = a << 8;
      v = floor + sh(sh(y + bend, 1) * (65535 - floor), 15);
      f = y - bend;
    } else if (mode === 2) {
      this.phase = u32(this.phase + 3221225 + a * 429497);
      const s = sine(), depth = Math.trunc(y * a / 15);
      f = y + sh(depth * sh(s * 19661, 15), 15);
      v = y - sh(Math.trunc(depth / 10) * (32768 + s), 16);
    } else if (mode === 3) {
      if (a === 0) { this.slow = y * 256; }
      else {
        const tau = 200 + a * 200;
        this.slow += Math.trunc((y * 256 - this.slow) / tau);
        this.phase = u32(this.phase + 214748);
        const s = sine(), base = sh(this.slow, 8);
        f = base + sh(Math.trunc(base * a / 15) * sh(s, 2), 15);
      }
    } else if (mode === 4) {
      this.phase = u32(this.phase + 21474836 + a * 4294967);
      const s = sine(), depth = Math.trunc(y * a / 15);
      f = y + sh(depth * sh(s, 1), 15);
      v = y - sh(Math.trunc(depth / 4) * (32768 + s), 16);
    } else if (mode === 5) {
      let x = sh(y * (256 + a * 48), 8) & 131071;
      f = x > 65535 ? 131071 - x : x;
    } else if (mode === 6) {
      if (a) {
        const levels = 17 - a;
        const q = sh(y * levels + 32768, 16);
        f = Math.trunc(q * 65535 / levels);
        this.stepv += sh(f - this.stepv, 2);
        v = this.stepv;
      }
    } else if (mode === 7) {
      f = y + Math.trunc((65535 - 2 * y) * a / 15);
    } else if (mode === 8) {
      const hz = sh((2 + 2 * a) * (65535 - y), 8);
      this.phase = u32(this.phase + 2147484 + hz * 4194);
      const gate = Math.max(-32767, Math.min(32767, sine() * 4));
      const open = 32768 + gate, depth = a * 4369;
      const gain = 65535 - sh(depth * sh(65535 - open, 1), 15);
      v = y - sh(y * (65535 - gain), 16);
    }
    return [Math.max(0, Math.min(65535, v)), Math.max(0, Math.min(65535, f))];
  }
}
// VCA and filter envelopes for one strike's values.
function shapeStrike(values, a, mode) {
  const sh8 = new AsymShaper();
  for (let n = 0; n < 40; ++n) sh8.process(0, a, mode);
  sh8.trigger();
  const vca = [], flt = [];
  for (const y of values) { const [v, f] = sh8.process(y, a, mode); vca.push(v); flt.push(f); }
  return { vca, flt };
}
// The filter envelope for a run of envelope values, from a settled delay
// line (40 blocks of silence first, as in morph_test).
function filterTrack(values, asym) {
  const d = new EnvelopeDelay();
  const delay = Math.trunc(asym * ENV_DELAY_MAX / 15);
  for (let n = 0; n < 40; ++n) d.process(0, delay);
  return values.map(v => filterCurve(d.process(v, delay), asym));
}
`;

// --- Check against the C++ envelope ---------------------------------------
const engine = new Function('LUT_EXPO', 'LUT_INC', 'KNOTS', 'WAV_SINE',
    ENGINE + '; return { morph, Envelope, vcaGain, filterTrack, AsymShaper };')(LUT_EXPO, LUT_INC, KNOTS, WAV_SINE);
{
  const rows = fs.readFileSync('test_host/envelopes.csv', 'utf8').trim().split(/\r?\n/).slice(1)
      .map(l => l.split(',').map(Number));
  let checked = 0, bad = 0;
  // Clean envelopes: 17 knob positions, every 8th block.
  for (let k = 0; k <= 16; ++k) {
    const want = rows.filter(r => r[0] === k && r[1] === 0);
    const e = new engine.Envelope();
    e.update(engine.morph(Math.floor(k * 65535 / 16)), 0);
    e.trigger();
    for (let n = 0, w = 0; w < want.length; ++n) {
      const v = e.render();
      if (n % 8 === 0) { ++checked; if (v !== want[w][4]) ++bad; ++w; }
    }
  }
  // Jittered strikes at full depth: 9 states, 6 strikes each.
  for (let s = 0; s < 9; ++s) {
    const e = new engine.Envelope();
    e.update(engine.morph(Math.floor(s * 65535 / 8)), 65535);
    for (let strike = 0; strike < 6; ++strike) {
      const want = rows.filter(r => r[0] === s * 2 && r[1] === 1 && r[2] === strike);
      e.trigger();
      for (let n = 0, w = 0; ; ++n) {
        const v = e.render();
        if (n % 8 === 0 && w < want.length) { ++checked; if (v !== want[w][4]) ++bad; ++w; }
        if (e.segment === 2) break;
      }
    }
  }
  // ASYM: the delayed, curved filter envelope (test_host/asym.csv).
  const arows = fs.readFileSync('test_host/asym.csv', 'utf8').trim().split(/\r?\n/).slice(1)
      .map(l => l.split(',').map(Number));
  for (const state of [0, 4]) {
    for (const asym of [0, 7, 14]) {
      const want = arows.filter(r => r[0] === state && r[1] === asym);
      const flt = engine.filterTrack(want.map(r => r[3]), asym);
      want.forEach((r, i) => { ++checked; if (flt[i] !== r[4]) ++bad; });
    }
  }
  // AMOD: every mode at ASYM 0, 8, 15 over two DRUM strikes (amod.csv).
  const mrows = fs.readFileSync('test_host/amod.csv', 'utf8').trim().split(/\r?\n/).slice(1)
      .map(l => l.split(',').map(Number));
  for (let mode = 0; mode < 9; ++mode) {
    for (const asym of [0, 8, 15]) {
      const want = mrows.filter(r => r[0] === mode && r[1] === asym);
      const sh9 = new engine.AsymShaper();
      want.forEach(r => {
        if (r[2] % 1600 === 0) sh9.trigger();
        const [v, f] = sh9.process(r[3], asym, mode);
        checked += 2;
        if (v !== r[4]) ++bad;
        if (f !== r[5]) ++bad;
      });
    }
  }
  if (!checked || bad) {
    throw new Error(`engine differs from the firmware: ${bad} of ${checked} samples`);
  }
  console.log(`engine matches the firmware envelope: ${checked} samples`);
}

// --- The page ---------------------------------------------------------------
const html = `<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Envelope Explorer</title>
<style>
:root { --bg:#fbfaf7; --fg:#1d1d1b; --muted:#6b6a65; --line:#dedad2; --panel:#ffffff;
  --env:#1f5fbf; --jit:#9fb9e3; --vca:#c2462e; --flt:#2f8f5b; --cross:#8a877f; }
@media (prefers-color-scheme: dark) { :root:not([data-theme="light"]) {
  --bg:#141414; --fg:#ecebe7; --muted:#a3a19a; --line:#34332f; --panel:#1c1c1b;
  --env:#7fb0ff; --jit:#3a5276; --vca:#ef7a5d; --flt:#5fc08a; --cross:#77746d; } }
:root[data-theme="dark"] { --bg:#141414; --fg:#ecebe7; --muted:#a3a19a; --line:#34332f; --panel:#1c1c1b;
  --env:#7fb0ff; --jit:#3a5276; --vca:#ef7a5d; --flt:#5fc08a; --cross:#77746d; }
* { box-sizing: border-box; }
body { margin: 0; background: var(--bg); color: var(--fg); font: 15px/1.5 system-ui, sans-serif; }
main { max-width: 1080px; margin: 0 auto; padding: 24px 16px 48px; }
h1 { font-size: 22px; margin: 0 0 2px; } h2 { font-size: 16px; margin: 0 0 6px; }
p { color: var(--muted); margin: 2px 0 14px; max-width: 72ch; }
.controls { display: grid; grid-template-columns: repeat(auto-fill, minmax(190px, 1fr)); gap: 10px 18px;
  background: var(--panel); border: 1px solid var(--line); border-radius: 10px; padding: 14px 16px; }
.controls label { display: flex; flex-direction: column; font-size: 13px; color: var(--muted); }
.controls .v { color: var(--fg); font-weight: 600; font-variant-numeric: tabular-nums; }
.controls input[type=range] { width: 100%; accent-color: var(--env); }
.controls select { font: inherit; padding: 2px 4px; background: var(--panel); color: var(--fg);
  border: 1px solid var(--line); border-radius: 6px; }
.card { background: var(--panel); border: 1px solid var(--line); border-radius: 10px; padding: 14px 16px; margin-top: 14px; }
.row { display: grid; grid-template-columns: 2fr 1fr; gap: 14px; }
@media (max-width: 760px) { .row { grid-template-columns: 1fr; } }
svg { width: 100%; height: auto; display: block; touch-action: none; }
.axis { stroke: var(--line); } .tick { fill: var(--muted); font-size: 11px; }
.grid { stroke: var(--line); stroke-dasharray: 2 3; }
.l-env { fill: none; stroke: var(--env); stroke-width: 2.2; }
.l-jit { fill: none; stroke: var(--jit); stroke-width: 1.2; }
.l-vca { fill: none; stroke: var(--vca); stroke-width: 1.8; stroke-dasharray: 6 3; }
.l-flt { fill: none; stroke: var(--flt); stroke-width: 1.8; stroke-dasharray: 2 3; }
.l-ref { fill: none; stroke: var(--line); stroke-width: 1.2; }
.cross { stroke: var(--cross); stroke-width: 1; }
.legend { display: flex; flex-wrap: wrap; gap: 14px; font-size: 13px; color: var(--muted); margin: 6px 0 0; }
.sw { display: inline-block; width: 18px; height: 0; border-top: 2.5px solid; vertical-align: middle; margin-right: 5px; }
.stats { display: grid; grid-template-columns: repeat(auto-fill, minmax(150px, 1fr)); gap: 8px; margin-top: 10px; }
.stat { font-size: 12px; color: var(--muted); } .stat b { display: block; font-size: 17px; color: var(--fg); font-variant-numeric: tabular-nums; }
#tip { font-size: 13px; color: var(--fg); min-height: 1.5em; font-variant-numeric: tabular-nums; }
</style></head>
<body><main>
<h1>Envelope explorer</h1>
<p>MicroBraids-LNX step 9. The curves run the firmware's own envelope code (checked sample for sample against the module's),
so what you see is what the VCA and the filter get. Hover or touch the chart for values.</p>

<div class="controls">
  <label>FINE <span class="v" id="fineV"></span><input id="fine" type="range" min="0" max="1000" value="150"></label>
  <label>JITR <span class="v" id="jitV"></span><input id="jit" type="range" min="0" max="15" value="6"></label>
  <label>ASYM <span class="v" id="asymV"></span><input id="asym" type="range" min="0" max="15" value="10"></label>
  <label>AMOD <select id="amod">
    <option value="0" selected>LAG: filter late, pressure then wind</option>
    <option value="1">SPLT: VCA lingers, filter closes early</option>
    <option value="2">WOBL: filter wobble, 3-9 Hz</option>
    <option value="3">SLOW: slow-motion filter glide</option>
    <option value="4">FLUT: 20-80 Hz flutter, growl</option>
    <option value="5">FOLD: folded filter envelope</option>
    <option value="6">STEP: staircase envelope</option>
    <option value="7">INVR: filter closes on the hit</option>
    <option value="8">BALL: bouncing-ball chop</option></select></label>
  <label>VCA depth <span class="v" id="vcaV"></span><input id="vca" type="range" min="0" max="15" value="15"></label>
  <label>Notes <select id="rate">
    <option value="0">single strikes (6, overlaid)</option>
    <option value="1">1 per second</option><option value="2">2 per second</option>
    <option value="4" selected>4 per second</option><option value="8">8 per second</option></select></label>
</div>

<div class="card">
  <h2 id="title"></h2>
  <svg id="chart" viewBox="0 0 900 340" role="img" aria-label="envelope over time"></svg>
  <div id="tip">&nbsp;</div>
  <div class="legend">
    <span><i class="sw" style="border-color:var(--env)"></i>envelope (no jitter)</span>
    <span><i class="sw" style="border-color:var(--jit)"></i>strikes with jitter</span>
    <span><i class="sw" style="border-color:var(--vca);border-top-style:dashed"></i>VCA gain (depth)</span>
    <span><i class="sw" style="border-color:var(--flt);border-top-style:dotted"></i>filter envelope (AMOD, ASYM)</span>
  </div>
  <div class="stats" id="stats"></div>
</div>

<div class="row">
  <div class="card">
    <h2>Notes in a row: VCA and filter</h2>
    <p id="trainNote"></p>
    <svg id="train" viewBox="0 0 600 220" role="img" aria-label="VCA gain over a run of notes"></svg>
  </div>
  <div class="card">
    <h2 id="asymTitle">ASYM close up</h2>
    <p id="asymNote"></p>
    <svg id="asymChart" viewBox="0 0 300 240" role="img" aria-label="the start of a strike: envelope and filter envelope"></svg>
  </div>
</div>
</main>
<script>
const LUT_EXPO = ${JSON.stringify(LUT_EXPO)};
const LUT_INC = ${JSON.stringify(LUT_INC.slice(0, 128))};
const KNOTS = ${JSON.stringify(KNOTS)};
const WAV_SINE = ${JSON.stringify(WAV_SINE.slice(0, 257))};
const STATES = ${JSON.stringify(STATES)};
${ENGINE}
const $ = id => document.getElementById(id);
const NS = 'http://www.w3.org/2000/svg';
const el = (tag, attrs) => { const e = document.createElementNS(NS, tag); for (const k in attrs) e.setAttribute(k, attrs[k]); return e; };
const db = g => g <= 0 ? '-inf' : (20 * Math.log10(g / 65535)).toFixed(1);
const pct = v => Math.round(v / 655.35) + '%';
const fmtMs = ms => ms >= 1000 ? (ms / 1000).toFixed(2) + ' s' : Math.round(ms) + ' ms';

function settings() {
  const fine = +$('fine').value / 1000;
  const position = Math.min(65535, Math.round(fine * 65535));
  const m = morph(position);
  const jitr = +$('jit').value;
  const jitter = (jitr * 4369 * m.jitter_zone) >> 8;
  return { fine, position, m, jitr, jitter, asym: +$('asym').value, amod: +$('amod').value, depth: +$('vca').value, rate: +$('rate').value };
}

// One strike to the end (blocks at 4 kHz).
function strike(env) {
  env.trigger();
  const v = [];
  for (let n = 0; n < 4000 * 20; ++n) { v.push(env.render()); if (env.segment === 2) break; }
  return v;
}

function niceStep(range) {
  const steps = [10, 20, 50, 100, 200, 250, 500, 1000, 2000, 5000];
  return steps.find(s => range / s <= 7) || 10000;
}

function drawChart(svg, W, H, tMax, series, opts) {
  svg.textContent = '';
  const L = 44, R = 30, T = 10, B = 26;
  const x = ms => L + ms / tMax * (W - L - R);
  const y = v => T + (1 - v / 65535) * (H - T - B);
  for (const v of [0, 0.25, 0.5, 0.75, 1]) {
    svg.appendChild(el('line', { x1: L, x2: W - R, y1: y(v * 65535), y2: y(v * 65535), class: v ? 'grid' : 'axis' }));
    const t = el('text', { x: L - 6, y: y(v * 65535) + 4, class: 'tick', 'text-anchor': 'end' });
    t.textContent = Math.round(v * 100) + '%'; svg.appendChild(t);
  }
  const step = niceStep(tMax);
  for (let ms = 0; ms <= tMax + 1e-6; ms += step) {
    const t = el('text', { x: x(ms), y: H - 8, class: 'tick', 'text-anchor': 'middle' });
    t.textContent = fmtMs(ms); svg.appendChild(t);
    svg.appendChild(el('line', { x1: x(ms), x2: x(ms), y1: y(0), y2: y(0) + 4, class: 'axis' }));
  }
  for (const s of series) {
    let d = '';
    const every = Math.max(1, Math.floor(s.values.length / 900));
    for (let n = 0; n < s.values.length; n += every) {
      d += (n ? 'L' : 'M') + x((s.start || 0) + n / 4).toFixed(1) + ' ' + y(s.values[n]).toFixed(1);
    }
    if (s.values.length) d += 'L' + x((s.start || 0) + (s.values.length - 1) / 4).toFixed(1) + ' ' + y(s.values[s.values.length - 1]).toFixed(1);
    svg.appendChild(el('path', { d, class: s.cls }));
  }
  const cross = el('line', { x1: 0, x2: 0, y1: T, y2: y(0), class: 'cross', visibility: 'hidden' });
  svg.appendChild(cross);
  if (opts && opts.onHover) {
    const move = ev => {
      const r = svg.getBoundingClientRect();
      const px = (ev.clientX - r.left) / r.width * W;
      const ms = Math.max(0, Math.min(tMax, (px - L) / (W - L - R) * tMax));
      cross.setAttribute('x1', x(ms)); cross.setAttribute('x2', x(ms)); cross.setAttribute('visibility', 'visible');
      opts.onHover(ms);
    };
    svg.onpointermove = move; svg.onpointerdown = move;
    svg.onpointerleave = () => { cross.setAttribute('visibility', 'hidden'); opts.onLeave && opts.onLeave(); };
  }
}

function firstBelow(values, start, level) {
  for (let n = start; n < values.length; ++n) if (values[n] < level) return n / 4;
  return values.length / 4;
}

function update() {
  const s = settings();
  const k = Math.min(8, Math.round(s.fine * 8));
  const between = s.m.frac > 0 && s.m.frac < 256 && s.m.index < 8;
  $('fineV').textContent = Math.round(s.fine * 100) + '% ' + (between && s.m.frac > 8 && s.m.frac < 248
      ? STATES[s.m.index] + ' → ' + STATES[s.m.index + 1] : STATES[k]);
  $('jitV').textContent = s.jitr + (s.jitr ? ' (' + Math.round(s.jitter / 655.35) + '% here)' : ' (off)');
  $('asymV').textContent = s.asym;
  $('vcaV').textContent = s.depth ? s.depth : '0 (VCA open)';

  // Clean envelope and jittered strikes.
  const clean = new Envelope(); clean.update(s.m, 0);
  const env = strike(clean);
  const jit = new Envelope(); jit.update(s.m, s.jitter);
  const strikes = [];
  for (let i = 0; i < 6; ++i) strikes.push(strike(jit));
  const longest = Math.max(env.length, ...strikes.map(v => v.length));
  const tMax = Math.max(50, longest / 4 * 1.05);
  const shaped = shapeStrike(env, s.asym, s.amod);
  const vca = shaped.vca.map(v => vcaGain(v, s.depth));
  const flt = shaped.flt;
  const series = s.jitr ? strikes.map(v => ({ values: v, cls: 'l-jit' })) : [];
  series.push({ values: flt, cls: 'l-flt' }, { values: vca, cls: 'l-vca' }, { values: env, cls: 'l-env' });
  let peak = 0; for (let n = 1; n < env.length; ++n) if (env[n] > env[peak]) peak = n;
  $('title').textContent = 'One strike: ' + (between && s.m.frac > 8 && s.m.frac < 248
      ? STATES[s.m.index] + ' → ' + STATES[s.m.index + 1] : STATES[k]);
  drawChart($('chart'), 900, 340, tMax, series, {
    onHover: ms => {
      const n = Math.min(env.length - 1, Math.round(ms * 4));
      $('tip').textContent = 't = ' + fmtMs(ms) + '   envelope ' + pct(env[n] || 0) + '   VCA ' + db(vca[n] || 0) +
          ' dB   filter env ' + pct(flt[n] || 0) + (s.jitr ? '   strikes ' + strikes.map(v => pct(v[Math.min(v.length - 1, Math.round(ms * 4))] || 0)).join(' ') : '');
    },
    onLeave: () => { $('tip').innerHTML = '&nbsp;'; },
  });
  const stats = [
    ['attack (to peak)', fmtMs(peak / 4)],
    ['down to -6 dB', fmtMs(firstBelow(env, peak, 32768))],
    ['down to -20 dB', fmtMs(firstBelow(env, peak, 6554))],
    ['end', fmtMs(env.length / 4)],
    ['punch', Math.round(s.m.punch / 2.55) + '% of the level'],
    ['jitter here', s.jitr ? Math.round(s.jitter / 655.35) + '% of full' : 'off'],
    ['filter lag (LAG)', s.amod === 0 && s.asym ? (Math.trunc(s.asym * ENV_DELAY_MAX / 15) / 4).toFixed(1) + ' ms' : 'none'],
  ];
  $('stats').innerHTML = stats.map(([a, b]) => '<div class="stat">' + a + '<b>' + b + '</b></div>').join('');

  // Notes in a row: one envelope retriggered, 3 s.
  const rate = s.rate || 2;
  const period = Math.round(4000 / rate);
  const train = new Envelope(); train.update(s.m, s.jitter);
  const trainShaper = new AsymShaper();
  const g = [], gf = [];
  let minGain = 65535;
  for (let n = 0; n < 12000; ++n) {
    if (n % period === 0) { train.trigger(); trainShaper.trigger(); }
    const [sv, sf] = trainShaper.process(train.render(), s.asym, s.amod);
    gf.push(sf);
    const v = vcaGain(sv, s.depth);
    g.push(v);
    if (n >= period && n % period === period - 1) minGain = Math.min(minGain, v);
  }
  $('trainNote').textContent = rate + ' notes per second' + (s.rate ? '' : ' (pick a rate under Notes)') +
      ': the VCA falls to ' + db(minGain) + ' dB before the next note' + (s.depth ? '' : ' (VCA depth 0: always open)') + '.';
  drawChart($('train'), 600, 220, 3000, [{ values: gf, cls: 'l-flt' }, { values: g, cls: 'l-vca' }]);

  // ASYM close up: the start of the strike, envelope against filter envelope.
  const lagMs = Math.trunc(s.asym * ENV_DELAY_MAX / 15) / 4;
  const zoom = Math.min(env.length / 4, Math.max(120, peak / 4 + 60 + lagMs));
  const nZoom = Math.round(zoom * 4);
  drawChart($('asymChart'), 300, 240, zoom, [
    { values: flt.slice(0, nZoom), cls: 'l-flt' },
    { values: vca.slice(0, nZoom), cls: 'l-vca' },
    { values: env.slice(0, nZoom), cls: 'l-env' },
  ]);
  const NOTES = [
    'LAG: the VCA follows the envelope at once; the filter hears it ' + lagMs.toFixed(1) + ' ms later, rounded in (it still reaches the full peak), on a contrast curve that keeps the level. Pressure first, then the wind.',
    'SPLT: the VCA opens early and lingers, the filter opens late and closes early.',
    'WOBL: the filter wobbles at ' + (3 + 0.4 * s.asym).toFixed(1) + ' Hz while the note sounds, with a little tremolo.',
    'SLOW: the filter follows through a ' + Math.round((200 + s.asym * 200) / 4) + ' ms glide and drifts slowly on top.',
    'FLUT: ' + (20 + 4 * s.asym) + ' Hz flutter on the filter and the VCA.',
    'FOLD: the filter envelope folds back ' + ((256 + s.asym * 48) / 256).toFixed(1) + ' times: the filter opens and closes again as the note decays.',
    'STEP: ' + (s.asym ? (17 - s.asym) + ' steps' : 'no steps') + ' on the VCA and the filter.',
    'INVR: the filter closes on the hit and opens as the note dies.',
    'BALL: the VCA chops faster and faster as the note decays, up to ' + (4 + 2 * s.asym) + ' Hz.',
  ];
  $('asymTitle').textContent = 'ASYM close up: ' + AMODES[s.amod];
  $('asymNote').textContent = s.asym ? NOTES[s.amod] : 'ASYM 0: every mode passes the envelope through unchanged.';
}
for (const id of ['fine', 'jit', 'asym', 'amod', 'vca', 'rate']) $(id).addEventListener('input', update);
update();
</script>
</body></html>
`;
fs.mkdirSync(require('path').dirname(out), { recursive: true });
fs.writeFileSync(out, html);
console.log('wrote', out);

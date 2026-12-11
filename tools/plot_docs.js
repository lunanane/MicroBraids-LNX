// Builds the documentation page docs/index.html: every feature of
// MicroBraids-LNX with plots of what the firmware actually does. The data
// comes from the host programs, which run the firmware's own classes:
//
//   test_host/morph_test test_host/envelopes.csv test_host/asym.csv test_host/amod.csv
//   test_host/filter_test                 (test_host/filter_response.csv)
//   test_host/doc_data                    (build/docs/*.csv)
//   node tools/plot_docs.js [docs/index.html]
//
// Static (no scripts): it prints to PDF as it is (docs/MicroBraids-LNX.pdf).
const fs = require('fs');

const out = process.argv[2] || 'docs/index.html';

function readCsv(path) {
  const lines = fs.readFileSync(path, 'utf8').trim().split(/\r?\n/);
  const head = lines.shift().split(',');
  return lines.map(l => {
    const v = l.split(',');
    const row = {};
    head.forEach((h, i) => { row[h] = isNaN(+v[i]) ? v[i] : +v[i]; });
    return row;
  });
}
function groupBy(rows, key) {
  const m = new Map();
  for (const r of rows) {
    const k = key(r);
    if (!m.has(k)) m.set(k, []);
    m.get(k).push(r);
  }
  return m;
}

const env = readCsv('test_host/envelopes.csv');
const amodDrum = readCsv('test_host/amod.csv');
const flt = readCsv('test_host/filter_response.csv');
const shapes = readCsv('build/docs/shapes.csv');
const glyphs = readCsv('build/docs/glyphs.csv');
const scale = readCsv('build/docs/scale.csv');
const seq = readCsv('build/docs/seq.csv');
const mglyphs = readCsv('build/docs/mglyphs.csv');

const VERSION = (() => {
  const src = fs.readFileSync('braids/settings.cc', 'utf8');
  return src.match(/"(LN\d+)", NULL \}/)[1];
})();

const STATES = ['STRIKE', 'DRUM', 'PLUCK', 'RING', 'BOW', 'SWELL', 'PAD',
                'BREATH', 'REVERSE'];
const SLOTS = ['MRPH', 'PNCH', 'STAK', 'CLAP', 'BNCE', 'GHST', 'BLOM', 'GATE',
               'BELL', 'HUMP', 'SWEL', 'STRS', 'VIBE', 'LOOP', 'RAND', 'GLTC'];
const SLOT_TEXT = {
  PNCH: 'Punch: instant attack, a 6 ms hold at the top, then an exponential decay over T. The hold makes the hit land.',
  STAK: 'Accent stack: like PNCH, but a hit that comes while the last one still sounds climbs a rung (55, 70, 85, 100%). After a rest it starts low again.',
  CLAP: 'Four hits 9 ms apart, each falling back to a sixth, then the tail over T.',
  BNCE: 'A bouncing ball: eight bounces, each lower and sooner. Drawn anew at every strike.',
  GHST: 'A hit, and a ghost note at 38% three quarters of T later.',
  BLOM: 'A hit that dips to a third, blooms back to 60%, then a long tail (2 T): the aftersound of a string or a bell.',
  GATE: 'A gate T long with soft 3 ms / 20 ms edges: organ, held notes.',
  BELL: 'A smooth bell curve, rise and fall T/2 each.',
  HUMP: 'Two swells, the second bigger ("wah-WAH"), then a release.',
  SWEL: 'A rushing swell over T, cut off in 15 ms: a reversed cymbal.',
  STRS: 'A staircase down: six levels, each held T/6.',
  VIBE: 'A long decay (1.5 T) with a 5.5 Hz tremolo that deepens as the note fades.',
  LOOP: 'Attack and decay again and again, one cycle per T, until the next trigger: pulses, a slow LFO, a buzz at short T.',
  RAND: 'A new organic contour at every strike: three swells of random height and length, falling.',
  GLTC: 'Glitch: the gate cut into nine random slices (some repeated, a stutter), each on or off, trending down.',
};
const STATE_TEXT = [
  'A 0.2 s strike with a snap ("punch") right at the start.',
  'A 0.35 s drum with a membrane-like punch.',
  'A 0.7 s pluck.',
  'A ring: an instant attack, a 2 s decay.',
  'A bowed note: a soft 30 ms attack, a 1.75 s decay.',
  'A swell: a slower attack, then the decay.',
  'A pad: a slow attack and a 2.7 s decay.',
  'A breath: a slow rise and fall.',
  'A reverse swell, rising to a sudden end.',
];
const DRAWN = new Set(['BNCE', 'RAND', 'GLTC']);
const AMODS = ['LAG', 'SPLT', 'WOBL', 'SLOW', 'FLUT', 'FOLD', 'STEP', 'INVR', 'BALL'];
const AMOD_TEXT = {
  LAG: 'The filter hears the envelope up to 25 ms late, rounded in, on a contrast curve; the VCA hears it at once. Pressure first, then the wind. Full level kept.',
  SPLT: 'The VCA opens early and lingers, the filter opens late and closes early.',
  WOBL: 'A 3–9 Hz wobble on the filter, with a little tremolo.',
  SLOW: 'The filter follows through a 0.1–0.8 s glide that drifts slowly.',
  FLUT: '20–80 Hz flutter on filter and VCA: a growl.',
  FOLD: 'The filter envelope folded up to 3.8 times: it opens and closes again as the note decays.',
  STEP: 'A staircase, 16 down to 2 steps; the VCA steps are rounded over a millisecond.',
  INVR: 'The filter closes on the hit and opens as the note dies.',
  BALL: 'The VCA chops at 2 Hz on the strike, faster as the note decays (up to 34 Hz): a bouncing ball coming to rest.',
};

// --- 14-segment display ---------------------------------------------------
const SEG = {
  a: [5, 5, 35, 5], b: [35, 5, 35, 30], c: [35, 30, 35, 55], d: [5, 55, 35, 55],
  e: [5, 30, 5, 55], f: [5, 5, 5, 30], g: [5, 5, 20, 30], h: [20, 5, 20, 30],
  j: [35, 5, 20, 30], k: [20, 30, 35, 30], l: [20, 30, 35, 55],
  m: [20, 30, 20, 55], n: [20, 30, 5, 55], p: [5, 30, 20, 30],
};
// Glyph 0xA1 + 3 * left + right (braids/resources/characters.py).
const PLOT_GLYPHS = ['d', 'nk', 'nj', 'pl', 'pk', 'pj', 'gl', 'gk', 'a'];
function displaySvg(glyphIdx) {
  const w = 4 * 34 + 10, h = 58;
  let s = `<svg viewBox="0 0 ${w} ${h}" class="display" role="img" aria-label="module display">`;
  s += `<rect x="0" y="0" width="${w}" height="${h}" rx="6" class="display-bg"/>`;
  glyphIdx.forEach((g, i) => {
    const segs = PLOT_GLYPHS[g];
    for (const name of Object.keys(SEG)) {
      const [x1, y1, x2, y2] = SEG[name];
      const x = 8 + i * 34, y = 6, sc = 0.8;
      s += `<line x1="${x + x1 * sc}" y1="${y + y1 * sc}" x2="${x + x2 * sc}" y2="${y + y2 * sc}" class="${segs.includes(name) ? 'seg-on' : 'seg-off'}"/>`;
    }
  });
  return s + '</svg>';
}

// At most about one point per 0.7 px, keeping every point where the
// line turns sharply (steps, hits), so edges stay crisp.
function thin(pts, W) {
  const n = Math.ceil(pts.length / (W * 0.8));
  if (n <= 1) return pts;
  const outp = [pts[0]];
  for (let i = 1; i < pts.length - 1; ++i) {
    const jump = Math.abs(pts[i + 1][1] - pts[i][1]) > 12000 || Math.abs(pts[i][1] - pts[i - 1][1]) > 12000;
    if (i % n === 0 || jump) outp.push(pts[i]);
  }
  outp.push(pts[pts.length - 1]);
  return outp;
}

// --- generic time chart -----------------------------------------------------
// series: [{ pts: [[t, v], ...] (v 0..65535), cls }]
function chart({ W = 260, H = 110, tmax, ticks, series, marks = [], label = '' }) {
  const L = 8, R = 8, Tp = 8, B = 18;
  const x = t => L + (t / tmax) * (W - L - R);
  const y = v => Tp + (1 - v / 65535) * (H - Tp - B);
  let s = `<svg viewBox="0 0 ${W} ${H}" class="chart" role="img" aria-label="${label}">`;
  s += `<line x1="${L}" y1="${y(0)}" x2="${W - R}" y2="${y(0)}" class="axis"/>`;
  s += `<line x1="${L}" y1="${y(65535)}" x2="${W - R}" y2="${y(65535)}" class="grid"/>`;
  for (const [t, text] of ticks) {
    s += `<line x1="${x(t)}" y1="${y(0)}" x2="${x(t)}" y2="${y(0) + 3}" class="axis"/>`;
    s += `<text x="${x(t)}" y="${H - 4}" class="tick" text-anchor="${x(t) > W - R - 12 ? 'end' : (x(t) < L + 12 ? 'start' : 'middle')}">${text}</text>`;
  }
  for (const m of marks) {
    s += `<line x1="${x(m.t)}" y1="${y(65535)}" x2="${x(m.t)}" y2="${y(0)}" class="${m.cls}"/>`;
    if (m.text) s += `<text x="${x(m.t) + 3}" y="${y(65535) + 9}" class="tick">${m.text}</text>`;
  }
  for (const ser of series) {
    let pts = ser.pts.filter(p => p[0] <= tmax);
    pts = thin(pts, W);
    s += `<polyline class="${ser.cls}" points="${pts.map(([t, v]) => `${x(t).toFixed(1)},${y(v).toFixed(1)}`).join(' ')}"/>`;
  }
  return s + '</svg>';
}
const secTicks = (tmax, step) => {
  const r = [];
  for (let t = 0; t <= tmax + 1e-9; t += step) r.push([t, (Math.round(t * 100) / 100) + ' s']);
  return r;
};
const legend = items => `<div class="legend">${items.map(([cls, text]) =>
  `<span><i class="sw ${cls}"></i>${text}</span>`).join('')}</div>`;

// --- one envelope: a strike and the pattern on one time axis ------------
const PATTERN = [0, 0.25, 0.5, 0.625, 0.75, 1.0, 1.5, 2.25];  // test_host/doc_data.cc
const seqBy = groupBy(seq, r => `${r.id},${r.part}`);
function envDiagram(id, name, sub, text, glyphIdx) {
  const W = 940, H = 196, L = 40, R = 10, Tp = 26, B = 24, GAP = 34;
  const SINGLE = 2.5, SEQ = 3.0;
  const pps = (W - L - R - GAP) / (SINGLE + SEQ);
  const x0 = L, x1 = L + SINGLE * pps + GAP;
  const y = v => Tp + (1 - v / 65535) * (H - Tp - B);
  let g = `<svg viewBox="0 0 ${W} ${H}" class="chart" role="img" aria-label="${name}: one strike and a note pattern">`;
  for (const v of [0, 0.5, 1]) {
    g += `<text x="${L - 6}" y="${y(v * 65535) + 4}" class="tick big" text-anchor="end">${v * 100}%</text>`;
  }
  const part = (xs, tmax, rows, title, step) => {
    let p = '';
    const X = t => xs + t * pps;
    p += `<line x1="${X(0)}" y1="${y(65535)}" x2="${X(tmax)}" y2="${y(65535)}" class="grid"/>`;
    p += `<line x1="${X(0)}" y1="${y(32768)}" x2="${X(tmax)}" y2="${y(32768)}" class="grid"/>`;
    p += `<line x1="${X(0)}" y1="${y(0)}" x2="${X(tmax)}" y2="${y(0)}" class="axis"/>`;
    p += `<text x="${X(0)}" y="14" class="tick big strong">${title}</text>`;
    for (let t = 0; t <= tmax + 1e-9; t += step) {
      const anchor = t === 0 ? 'start' : (t >= tmax - 1e-9 ? 'end' : 'middle');
      p += `<line x1="${X(t)}" y1="${y(0)}" x2="${X(t)}" y2="${y(0) + 4}" class="axis"/>`;
      p += `<text x="${X(t)}" y="${H - 5}" class="tick big" text-anchor="${anchor}">${+t.toFixed(2)} s</text>`;
    }
    const pts = thin(rows.map(r => [r.t, r.value]), 2 * tmax * pps);
    p += `<polyline class="env thick" points="${pts.map(([t, v]) => `${X(t).toFixed(1)},${y(v).toFixed(1)}`).join(' ')}"/>`;
    return { p, X };
  };
  const a = part(x0, SINGLE, seqBy.get(`${id},0`), 'one strike', 0.5);
  const b = part(x1, SEQ, seqBy.get(`${id},1`), 'eight notes, JITR 6', 0.5);
  g += a.p + b.p;
  for (const t of PATTERN) {
    const X = b.X(t);
    g += `<line x1="${X}" y1="${y(65535)}" x2="${X}" y2="${y(0)}" class="probe"/>`;
    g += `<path d="M ${X - 4} ${y(0) + 9} L ${X + 4} ${y(0) + 9} L ${X} ${y(0) + 2} z" class="hit"/>`;
  }
  g += '</svg>';
  return `<figure class="panel envfig"><div class="envhead"><div><b class="ename">${name}</b>${sub ? `<span class="esub">${sub}</span>` : ''}
<p class="etext">${text}</p></div>${displaySvg(glyphIdx)}</div>${g}</figure>`;
}

// --- envelopes: MRPH ---------------------------------------------------------
const STEPS = 16;

// --- envelopes: the shape slots ---------------------------------------------
const byShape = groupBy(shapes, r => r.type);
function scalePanels() {
  return [0.1, 0.5, 2.0].map(T => {
    const rows = scale.filter(r => r.seconds === T);
    const tmax = 2 * T;
    const pts = rows.filter((r, i) => tmax < 0.5 || i % 4 === 0).map(r => [r.t, r.value]);
    const ticks = [[0, '0'], [T / 2, `${+(T / 2).toFixed(2)} s`], [T, `${T} s`], [1.5 * T, `${+(1.5 * T).toFixed(2)} s`], [2 * T, `${2 * T} s`]];
    return `<figure class="panel"><figcaption><b>CLAP</b><span>T = ${T} s</span></figcaption>${chart({ tmax, ticks, series: [{ cls: 'env', pts }], label: 'CLAP at T ' + T })}</figure>`;
  }).join('');
}

// --- jitter -------------------------------------------------------------------
function jitterPanel(title, sets, tmax, ticks) {
  const series = [];
  sets.forEach(([cls, pts]) => series.push({ cls, pts }));
  return `<figure class="panel"><figcaption><b>${title}</b></figcaption>${chart({ W: 440, H: 150, tmax, ticks, series, label: title })}</figure>`;
}
function jitterPanels() {
  const sets = [];
  const k = 1 * STEPS / 8;
  for (let strike = 0; strike < 6; ++strike) {
    const rows = env.filter(r => r.knob === k && r.jitter === 1 && r.strike === strike);
    if (rows.length) sets.push(['jit', rows.map(r => [r.t, r.env])]);
  }
  sets.push(['env thick', env.filter(r => r.knob === k && r.jitter === 0).map(r => [r.t, r.env])]);
  const p = groupBy(byShape.get(1), r => r.strike);
  const sets2 = [];
  for (let i = 1; i < 6; ++i) sets2.push(['jit', p.get(i).map(r => [r.t, r.value])]);
  sets2.push(['env thick', p.get(0).map(r => [r.t, r.value])]);
  return jitterPanel('MRPH, DRUM', sets, 0.6, secTicks(0.6, 0.1)) +
    jitterPanel('PNCH, T = 0.5 s', sets2, 1.2, secTicks(1.2, 0.2));
}

// --- AMOD ---------------------------------------------------------------------
const amodDrumBy = groupBy(amodDrum, r => `${r.mode},${r.asym}`);
function amodPanel(mode) {
  const full = amodDrumBy.get(`${mode},15`).filter((r, i) => i % 2 === 0);
  const half = amodDrumBy.get(`${mode},8`).filter((r, i) => i % 2 === 0);
  const t = r => r.n / 4000;
  const series = [
    { cls: 'src', pts: full.map(r => [t(r), r.env]) },
    { cls: 'flt-half', pts: half.map(r => [t(r), r.filter]) },
    { cls: 'flt', pts: full.map(r => [t(r), r.filter]) },
    { cls: 'vca', pts: full.map(r => [t(r), r.vca]) },
  ];
  return `<figure class="panel"><figcaption><b>${AMODS[mode]}</b></figcaption>` +
    chart({ W: 440, H: 140, tmax: 0.8, ticks: secTicks(0.8, 0.1), series, label: 'AMOD ' + AMODS[mode] }) +
    `<p class="cap">${AMOD_TEXT[AMODS[mode]]}</p></figure>`;
}
// --- filter -------------------------------------------------------------------
function filterPanel(type) {
  const W = 300, H = 170;
  const fx = f => 36 + (Math.log10(f) - 1.2) / (4.2 - 1.2) * (W - 46);
  const fy = db => 10 + (24 - Math.max(-60, Math.min(24, db))) / 84 * (H - 32);
  let s = `<svg viewBox="0 0 ${W} ${H}" class="chart" role="img" aria-label="${type} response">`;
  for (const db of [12, 0, -24, -48]) {
    s += `<line x1="36" y1="${fy(db)}" x2="${W - 10}" y2="${fy(db)}" class="${db === 0 ? 'axis' : 'grid'}"/>`;
    s += `<text x="32" y="${fy(db) + 3}" class="tick" text-anchor="end">${db}</text>`;
  }
  for (const [f, l] of [[20, '20'], [100, '100'], [1000, '1k'], [10000, '10k']]) {
    s += `<text x="${fx(f)}" y="${H - 6}" class="tick" text-anchor="middle">${l}</text>`;
  }
  const resColors = { 0: 'r0', 5: 'r1', 10: 'r2', 15: 'r3' };
  for (const res of [0, 5, 10, 15]) {
    for (const note of [36, 72, 108]) {
      const rows = flt.filter(r => r.type === type && r.res === res && r.cutoff_note === note);
      s += `<polyline class="resp ${resColors[res]}" points="${rows.map(r => `${fx(r.freq).toFixed(1)},${fy(r.db).toFixed(1)}`).join(' ')}"/>`;
    }
  }
  return `<figure class="panel"><figcaption><b>${type}</b><span>cutoff 65 Hz, 1 kHz, 8.4 kHz; dB</span></figcaption>${s}</svg></figure>`;
}

// --- COLOR path -------------------------------------------------------------
const PATH_NAMES = ['LINE', 'MIRR', 'SERP', 'ANTI'];
const PATHS = (() => {
  const src = fs.readFileSync('braids/braids.cc', 'utf8');
  const body = src.slice(src.indexOf('kColorPaths['), src.indexOf('};', src.indexOf('kColorPaths[')));
  const nums = body.slice(body.indexOf('{')).match(/-?\d+/g).map(Number);
  const paths = [];
  for (let p = 0; p < nums.length / 10; ++p) {
    paths.push([0, 1, 2, 3, 4].map(i => [nums[p * 10 + i * 2], nums[p * 10 + i * 2 + 1]]));
  }
  if (paths.length !== PATH_NAMES.length) throw new Error('kColorPaths: ' + paths.length + ' paths');
  return paths;
})();
function pathPanel(PATH, name) {
  const S = 200, M = 26, P = 22;
  const px = t => M + t / 32767 * (S - M - P);
  const py = c => S - M - c / 32767 * (S - M - P);
  let s = `<svg viewBox="0 0 ${S} ${S}" class="chart" role="img" aria-label="COLOR path ${name}">`;
  s += `<rect x="${px(0)}" y="${py(32767)}" width="${px(32767) - px(0)}" height="${py(0) - py(32767)}" class="plane"/>`;
  s += `<polyline class="path" points="${PATH.map(([t, c]) => `${px(t)},${py(c)}`).join(' ')}"/>`;
  PATH.forEach(([t, c], i) => {
    s += `<circle cx="${px(t)}" cy="${py(c)}" r="3" class="knot"/>`;
    const right = t > 26000;
    s += `<text x="${px(t) + (right ? -6 : 6)}" y="${py(c) + (c > 26000 ? 12 : -5)}" class="tick" text-anchor="${right ? 'end' : 'start'}">${i * 25}%</text>`;
  });
  s += `<text x="${(S + M) / 2}" y="${S - 6}" class="tick" text-anchor="middle">timbre →</text>`;
  s += `<text x="10" y="${(S - M) / 2}" class="tick" text-anchor="middle" transform="rotate(-90 10 ${(S - M) / 2})">colour →</text>`;
  return `<figure class="panel"><figcaption><b>${name}</b></figcaption>${s}</svg></figure>`;
}

// --- preset morph ---------------------------------------------------------------
// The glide as braids/preset_morph.h does it: every amount moves in a straight
// line to the new preset over the MORF time; a recall mid-glide starts from
// where the sound is, with the full MORF time again.
function morphPanel() {
  const W = 620, H = 150, tmax = 9, MORF = 5;
  const L = 34, R = 10, Tp = 10, B = 20;
  const x = t => L + t / tmax * (W - L - R);
  const y = v => Tp + (1 - v / 15) * (H - Tp - B);
  const glide = (a, b, t0, t) => t <= t0 ? a : (t >= t0 + MORF ? b : a + (b - a) * (t - t0) / MORF);
  const params = [
    { cls: 'vca', name: 'FLT', a: 3, b: 13, c: 6 },
    { cls: 'flt', name: 'RESO', a: 11, b: 4, c: 12 },
  ];
  let s = `<svg viewBox="0 0 ${W} ${H}" class="chart" role="img" aria-label="preset morph">`;
  for (const v of [0, 5, 10, 15]) {
    s += `<line x1="${L}" y1="${y(v)}" x2="${W - R}" y2="${y(v)}" class="${v ? 'grid' : 'axis'}"/>`;
    s += `<text x="${L - 4}" y="${y(v) + 3}" class="tick" text-anchor="end">${v}</text>`;
  }
  for (let t = 0; t <= tmax; ++t) s += `<text x="${x(t)}" y="${H - 5}" class="tick" text-anchor="middle">${t} s</text>`;
  const r1 = 1, r2 = 4;
  for (const [t, text] of [[r1, 'CV recalls preset B'], [r2, 'CV recalls preset C']]) {
    s += `<line x1="${x(t)}" y1="${y(15)}" x2="${x(t)}" y2="${y(0)}" class="probe"/>`;
    s += `<text x="${x(t) + 4}" y="${y(15) + 10}" class="tick">${text}</text>`;
  }
  for (const p of params) {
    const pts = [];
    for (let t = 0; t <= tmax; t += 0.05) {
      let v;
      if (t < r2) v = glide(p.a, p.b, r1, t);
      else v = glide(glide(p.a, p.b, r1, r2), p.c, r2, t);
      pts.push([t, v]);
    }
    s += `<polyline class="${p.cls}" points="${pts.map(([t, v]) => `${x(t).toFixed(1)},${y(v).toFixed(1)}`).join(' ')}"/>`;
    s += `<text x="${x(tmax) - 2}" y="${y(p.c) - 4}" class="tick" text-anchor="end">${p.name}</text>`;
  }
  return `<figure class="panel wide"><figcaption><b>MORF 5 s</b><span>two amounts of a voice while presets are recalled by CV</span></figcaption>${s}</svg></figure>`;
}

// --- signal flow -------------------------------------------------------------
function flowSvg() {
  const box = (x, y, w, h, title, sub, cls = 'box') =>
    `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="6" class="${cls}"/>` +
    `<text x="${x + w / 2}" y="${y + 18}" class="btitle" text-anchor="middle">${title}</text>` +
    (sub ? `<text x="${x + w / 2}" y="${y + 33}" class="bsub" text-anchor="middle">${sub}</text>` : '');
  const arrow = (x1, y1, x2, y2, cls = 'wire') => `<line x1="${x1}" y1="${y1}" x2="${x2}" y2="${y2}" class="${cls}" marker-end="url(#ah)"/>`;
  const path = (d, cls = 'wire') => `<path d="${d}" class="${cls}" fill="none" marker-end="url(#ah)"/>`;
  let s = `<svg viewBox="0 0 900 300" class="flow" role="img" aria-label="signal flow">
<defs><marker id="ah" viewBox="0 0 8 8" refX="7" refY="4" markerWidth="7" markerHeight="7" orient="auto"><path d="M0,0 L8,4 L0,8 z" class="ahead"/></marker></defs>`;
  const Y = 30, H = 44;
  s += box(10, Y, 130, H, 'Oscillator', 'WAVE · COLOR via PATH');
  s += box(165, Y, 90, H, 'BITS / RATE', 'decimate');
  s += box(280, Y, 90, H, 'DRIV', 'soft clipper');
  s += box(395, Y, 120, H, 'Filter', 'FILT · RESO');
  s += box(540, Y, 90, H, '+ SUB', 'sine −1 oct');
  s += box(655, Y, 90, H, 'VCA', 'depth VCA');
  s += box(770, Y, 110, H, 'SIGN · out', '');
  s += arrow(140, Y + 22, 163, Y + 22) + arrow(255, Y + 22, 278, Y + 22) + arrow(370, Y + 22, 393, Y + 22) +
       arrow(515, Y + 22, 538, Y + 22) + arrow(630, Y + 22, 653, Y + 22) + arrow(745, Y + 22, 768, Y + 22);
  // control row
  const Y2 = 150;
  s += box(10, Y2, 130, H, 'Trigger', 'TSRC · TDLY', 'box ctl');
  s += box(175, Y2, 180, H, 'Envelope  ENV', 'FINE: morph or time T · JITR', 'box env');
  s += box(395, Y2, 140, H, 'AMOD × ASYM', 'two envelopes out', 'box env');
  s += arrow(140, Y2 + 22, 173, Y2 + 22) + arrow(355, Y2 + 22, 393, Y2 + 22);
  // AMOD outputs: filter env up to the filter cutoff, vca env to the VCA
  s += path(`M 470 ${Y2} L 470 ${Y + H + 2}`, 'wire env');
  s += `<text x="476" y="${Y2 - 34}" class="bsub">filter env × FLT</text>`;
  s += path(`M 535 ${Y2 + 22} L 700 ${Y2 + 22} L 700 ${Y + H + 2}`, 'wire env');
  s += `<text x="706" y="${Y2 - 34}" class="bsub">VCA env × VCA</text>`;
  s += path(`M 265 ${Y2} L 265 ${Y2 - 25} L 75 ${Y2 - 25} L 75 ${Y + H + 2}`, 'wire env');
  s += `<text x="82" y="${Y2 - 30}" class="bsub">× FM, × COL</text>`;
  // knobs
  s += `<text x="455" y="${Y - 8}" class="bsub" text-anchor="middle">cutoff: TIMBRE + note/2</text>`;
  // presets
  const Y3 = 232;
  s += box(10, Y3, 130, H, 'FM jack', 'preset CV', 'box ctl');
  s += box(175, Y3, 180, H, 'Preset recall', '99 slots · SAVE · LOAD', 'box ctl');
  s += box(395, Y3, 300, H, 'MORF glide', 'FLT RESO FM COL VCA DRIV SUB ASYM JITR', 'box ctl');
  s += arrow(140, Y3 + 22, 173, Y3 + 22) + arrow(355, Y3 + 22, 393, Y3 + 22);
  s += `<text x="705" y="${Y3 + 26}" class="bsub">→ every amount above</text>`;
  return s + '</svg>';
}

// --- menu reference ---------------------------------------------------------
const MENU = [
  ['WAVE', 'model', 'the oscillator model, as stock Braids'],
  ['FLT', '0–15', 'envelope → filter cutoff, up to +8 octaves (→ timbre when FILT is OFF)'],
  ['RESO', '0–15', 'filter resonance; LP24 self-oscillates at 15'],
  ['FM', '0–15', 'envelope → pitch'],
  ['COL', '0–15', 'envelope → COLOR'],
  ['VCA', '0–15', 'envelope → VCA depth (0: always open)'],
  ['DRIV', '0–15', 'drive before the filter: +1 to +18 dB into a soft clipper'],
  ['SUB', '0–15', 'sine one octave down, after the filter, before the VCA'],
  ['ENV', '16 slots', 'the envelope: MRPH (the FINE morph) or one of 15 shapes timed by FINE'],
  ['ASYM', '0–15', 'amount of the AMOD mode (0: the envelope passes unchanged)'],
  ['JITR', '0–15', 'per-strike variation'],
  ['AMOD', '9 modes', 'how the envelope reaches VCA and filter'],
  ['SAVE', '1–99', 'save the voice, with the preset CV'],
  ['LOAD', '1–99', 'pick a preset, click to load it'],
  ['MORF', 'OFF, 0.1–10 s', 'glide time of a preset recalled by CV (default 5 s)'],
  ['META', 'OFF/ON', 'ON: the FM jack selects the model (stock), preset recall off'],
  ['FILT', 'LP12 LP24 BP12 HP12 OFF', 'filter type'],
  ['PATH', 'LINE MIRR SERP ANTI', "COLOR's path through the model's timbre × colour"],
  ['BITS', '', 'bit reduction, as stock'],
  ['RATE', '', 'sample rate reduction, as stock'],
  ['TSRC', 'EXT/AUTO', 'trigger source, as stock'],
  ['TDLY', '', 'trigger delay, as stock (also: let a preset load before the note)'],
  ['RANG', '', 'pitch range, as stock'],
  ['OCTV', '−2 … 2', 'octave, as stock'],
  ['QNTZ', 'scales', 'quantizer scale; the first position snaps to semitones (never off)'],
  ['ROOT', 'C … B', 'quantizer root'],
  ['FLAT', 'OFF/ON', 'as stock'],
  ['SIGN', '', 'signature waveshaping, as stock'],
  ['BRIG', '', 'display brightness'],
  ['CAL.', '', 'V/OCT calibration, as stock'],
  ['ZERO', 'long press', 'with COARSE fully down and nothing in V/OCT: that position becomes an exact C'],
  ['', '', 'CV tester, marquee (47 characters), version ' + VERSION],
];

const STEPLOG = [
  ['1', 'Pitch always snapped to semitones. FINE becomes the envelope morph; VCA becomes a depth; ATT, DEC and DRFT removed.'],
  ['2', 'The filter: TIMBRE = cutoff, COLOR = timbre/colour path, FILT, RESO, FLT. Out-of-range settings are clipped, calibration survives.'],
  ['3', 'Filter at half the CPU. Nine envelope states on FINE. JITR. The display plots the envelope, shows the cutoff in Hz and the note.'],
  ['4', 'Snappier envelope, so the VCA depth is audible. Stronger jitter. Fast square oscillator.'],
  ['5', 'PATH: four paths for COLOR (LINE, MIRR, SERP, ANTI).'],
  ['6', 'Longer decays (louder, like step 2). DRIV, SUB and ZERO. Each model kept inside its bass-safe timbre/colour range.'],
  ['7', 'ASYM as a lag: the filter hears the envelope up to 25 ms late. Oscillator tables moved to flash.'],
  ['8', 'AMOD: nine ways the envelope reaches VCA and filter (LAG, SPLT, WOBL, SLOW, FLUT, FOLD, STEP, INVR, BALL).'],
  ['9', 'LAG keeps the filter envelope\'s full level.'],
  ['10', 'Voice presets: 99 slots, SAVE/LOAD, recall by CV on the FM jack. Kept through firmware updates.'],
  ['11–12', 'Menu order: the sound-shaping entries first.'],
  ['13', 'MORF: presets recalled by CV glide in. LP24 saturation without branches and a six-block audio buffer against dropouts.'],
  ['14', 'ENV: 16 envelope slots. AMOD, ASYM and JITR work on all of them.'],
  ['15', 'LOAD loads only on a click and goes back to the menu. This manual.'],
];

const css = `
:root { --bg:#fbfaf7; --fg:#1d1d1b; --muted:#66645e; --line:#dcd8cf; --panel:#ffffff;
  --env:#1f5fbf; --jit:#a9c0e6; --jit2:#d9a3b8; --probe:#d5962a; --src:#b9b6ae;
  --vca:#1f5fbf; --flt:#d0532c; --flth:#efb39c; --seg-on:#ff4d3d; --seg-off:#3a2422; --disp:#140c0b;
  --r0:#9aa7b8; --r1:#5f86c0; --r2:#2b5fae; --r3:#c2462e; --plane:#f1eee6; --boxbg:#f4f2ec; --envbox:#e7eefb; }
@media (prefers-color-scheme: dark) { :root:not([data-theme="light"]) {
  --bg:#141414; --fg:#ecebe7; --muted:#a3a19a; --line:#34332f; --panel:#1c1c1b;
  --env:#7fb0ff; --jit:#3c5378; --jit2:#6b3a4d; --probe:#c58d2a; --src:#5a5953;
  --vca:#7fb0ff; --flt:#f08a62; --flth:#7a4636; --r0:#6f7c8d; --r1:#6f98d6; --r2:#9fc0f0; --r3:#ef7a5d;
  --plane:#232320; --boxbg:#222220; --envbox:#1d2738; } }
:root[data-theme="dark"] { --bg:#141414; --fg:#ecebe7; --muted:#a3a19a; --line:#34332f; --panel:#1c1c1b;
  --env:#7fb0ff; --jit:#3c5378; --jit2:#6b3a4d; --probe:#c58d2a; --src:#5a5953;
  --vca:#7fb0ff; --flt:#f08a62; --flth:#7a4636; --r0:#6f7c8d; --r1:#6f98d6; --r2:#9fc0f0; --r3:#ef7a5d;
  --plane:#232320; --boxbg:#222220; --envbox:#1d2738; }
* { box-sizing: border-box; }
body { margin:0; background:var(--bg); color:var(--fg); font:15px/1.55 system-ui, -apple-system, "Segoe UI", sans-serif; }
main { max-width: 980px; margin: 0 auto; padding: 28px 16px 56px; }
h1 { font-size: 28px; margin: 0 0 2px; letter-spacing: -0.01em; }
h2 { font-size: 20px; margin: 40px 0 6px; padding-top: 8px; border-top: 1px solid var(--line); }
h3 { font-size: 16px; margin: 22px 0 4px; }
p { max-width: 72ch; margin: 6px 0 12px; }
.lead { color: var(--muted); font-size: 16px; }
.muted { color: var(--muted); }
code, kbd { font: 13px ui-monospace, "Cascadia Mono", Consolas, monospace; background: var(--boxbg); padding: 1px 4px; border-radius: 3px; }
nav ol { columns: 2; padding-left: 20px; margin: 8px 0; } nav a { color: var(--env); text-decoration: none; }
.grid3 { display:grid; grid-template-columns: repeat(3, minmax(0, 1fr)); gap: 10px; }
.grid4 { display:grid; grid-template-columns: repeat(4, minmax(0, 1fr)); gap: 10px; }
.grid2 { display:grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 10px; }
@media (max-width: 720px) { .grid3, .grid4 { grid-template-columns: repeat(2, minmax(0, 1fr)); } nav ol { columns: 1; } }
@media (max-width: 460px) { .grid2, .grid3, .grid4 { grid-template-columns: minmax(0, 1fr); } }
.panel { margin:0; background:var(--panel); border:1px solid var(--line); border-radius:8px; padding:8px 10px 10px; break-inside: avoid; }
.panel.wide { margin: 10px 0; }
figcaption { font-size: 13px; margin-bottom: 2px; } figcaption span { color: var(--muted); margin-left: 8px; }
.cap { font-size: 12.5px; line-height: 1.4; color: var(--muted); margin: 4px 0 2px; }
.chart { width:100%; height:auto; display:block; }
.display { width: 120px; display:block; margin: 6px auto 0; }
.display-bg { fill: var(--disp); }
.seg-on { stroke: var(--seg-on); stroke-width: 3.2; stroke-linecap: round; }
.seg-off { stroke: var(--seg-off); stroke-width: 3.2; stroke-linecap: round; }
.axis { stroke: var(--muted); stroke-width: 1; } .grid { stroke: var(--line); stroke-width: 1; }
.probe { stroke: var(--probe); stroke-width: 1; stroke-dasharray: 2 3; }
.tick { fill: var(--muted); font-size: 11px; }
.env { fill:none; stroke: var(--env); stroke-width: 1.8; stroke-linejoin: round; }
.env.thick { stroke-width: 2.2; }
.hit { fill: var(--probe); }
.tick.big { font-size: 12px; } .tick.strong { fill: var(--fg); font-weight: 600; }
.envfig { margin: 12px 0; padding: 10px 14px 8px; }
.envhead { display: flex; justify-content: space-between; align-items: flex-start; gap: 16px; }
.envhead .display { margin: 0; flex: none; width: 110px; }
.ename { font-size: 18px; letter-spacing: 0.02em; } .esub { color: var(--muted); font-size: 13px; margin-left: 10px; }
.etext { margin: 2px 0 4px; font-size: 14px; }
.jit { fill:none; stroke: var(--jit); stroke-width: 1; }
.jit2 { fill:none; stroke: var(--jit2); stroke-width: 1; }
.src { fill:none; stroke: var(--src); stroke-width: 1.2; stroke-dasharray: 3 2; }
.vca { fill:none; stroke: var(--vca); stroke-width: 1.6; }
.flt { fill:none; stroke: var(--flt); stroke-width: 1.6; }
.flt-half { fill:none; stroke: var(--flth); stroke-width: 1.2; }
.resp { fill:none; stroke-width: 1.4; } .r0 { stroke: var(--r0); } .r1 { stroke: var(--r1); }
.r2 { stroke: var(--r2); } .r3 { stroke: var(--r3); }
.plane { fill: var(--plane); }
.path { fill:none; stroke: var(--fg); stroke-width: 2.2; } .knot { fill: var(--fg); }
.legend { display:flex; flex-wrap:wrap; gap: 16px; font-size: 13px; color: var(--muted); margin: 6px 0 10px; }
.sw { display:inline-block; width: 16px; height: 3px; vertical-align: middle; margin-right: 6px; border-radius: 2px; }
.sw.env, .sw.vca { background: var(--env); } .sw.jit { background: var(--jit); } .sw.jit2 { background: var(--jit2); }
.sw.flt { background: var(--flt); } .sw.flt-half { background: var(--flth); } .sw.probe { background: var(--probe); }
.sw.src { background: var(--src); } .sw.r0 { background: var(--r0); } .sw.r1 { background: var(--r1); }
.sw.r2 { background: var(--r2); } .sw.r3 { background: var(--r3); }
table { border-collapse: collapse; font-size: 14px; margin: 8px 0 14px; width: 100%; }
td, th { padding: 5px 12px 5px 0; text-align: left; border-bottom: 1px solid var(--line); vertical-align: top; }
th { font-size: 12px; text-transform: uppercase; letter-spacing: 0.04em; color: var(--muted); font-weight: 600; }
td:first-child { white-space: nowrap; font-weight: 600; }
.flow { width: 100%; height: auto; display: block; margin: 8px 0; }
.box { fill: var(--boxbg); stroke: var(--line); } .box.env { fill: var(--envbox); } .box.ctl { fill: var(--panel); }
.btitle { fill: var(--fg); font-size: 13px; font-weight: 600; } .bsub { fill: var(--muted); font-size: 10.5px; }
.wire { stroke: var(--muted); stroke-width: 1.4; } .wire.env { stroke: var(--env); } .ahead { fill: var(--muted); }
.matrix { display: grid; grid-template-columns: 48px repeat(3, minmax(0, 1fr)); gap: 4px 10px; align-items: center; break-inside: avoid; }
.mhead { font-size: 13px; font-weight: 600; text-align: center; } .mrow { font-size: 12px; font-weight: 600; }
.cell { background: var(--panel); border: 1px solid var(--line); border-radius: 6px; padding: 2px 4px; }
.note { border-left: 3px solid var(--probe); padding: 4px 12px; background: var(--panel); margin: 10px 0; }
@media print {
  :root { --bg:#ffffff; --panel:#ffffff; }
  body { font-size: 12.5px; } main { max-width: none; padding: 0; }
  h2 { break-before: page; border-top: none; margin-top: 0; } h2.keep { break-before: auto; }
  nav { break-after: page; } .panel, figure, table, .matrix, .flow { break-inside: avoid; }
  .grid3 { grid-template-columns: repeat(3, minmax(0, 1fr)); } .grid4 { grid-template-columns: repeat(4, minmax(0, 1fr)); }
  a { color: inherit; text-decoration: none; }
}
@page { size: A4; margin: 14mm 12mm; }
`;

const html = `<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>MicroBraids-LNX Manual</title><style>${css}</style></head>
<body><main>
<h1>MicroBraids-LNX</h1>
<p class="lead">A percussive, filtered voice firmware for the Braids / uBraids module. Version ${VERSION}.
Every plot on this page is drawn from the firmware's own code, run on a computer.</p>
<nav><ol>
<li><a href="#overview">What is different from stock Braids</a></li>
<li><a href="#flow">Signal flow</a></li>
<li><a href="#mrph">The envelope: MRPH, the FINE morph</a></li>
<li><a href="#slots">The envelope slots (ENV)</a></li>
<li><a href="#jitter">Jitter (JITR)</a></li>
<li><a href="#amod">AMOD and ASYM</a></li>
<li><a href="#filter">Filter, drive and sub</a></li>
<li><a href="#path">COLOR paths (PATH)</a></li>
<li><a href="#presets">Presets and morph (SAVE, LOAD, MORF)</a></li>
<li><a href="#menu">Menu reference</a></li>
<li><a href="#changes">Changes, step by step</a></li>
</ol></nav>

<h2 id="overview" class="keep">What is different from stock Braids</h2>
<table><tr><th>Control</th><th>Stock Braids</th><th>MicroBraids-LNX</th></tr>
<tr><td>V/OCT + COARSE</td><td>pitch</td><td>pitch, always snapped to semitones (with a little hysteresis)</td></tr>
<tr><td>FINE</td><td>fine tune</td><td>the envelope: on <code>MRPH</code> the morph strike → … → reverse; on the other <code>ENV</code> slots the time scale T, 8 ms – 6 s</td></tr>
<tr><td>TIMBRE knob + jack</td><td>timbre</td><td>filter cutoff, 20 Hz – 13 kHz (filter <code>OFF</code>: timbre, as stock)</td></tr>
<tr><td>COLOR knob + jack</td><td>colour</td><td>a path through the model's timbre × colour, chosen with <code>PATH</code>, kept in each model's bass-safe range</td></tr>
<tr><td>FM jack</td><td>pitch FM</td><td>preset CV: a saved preset loads when the CV comes back to where it was saved (<code>META</code> on: model select, as stock)</td></tr>
<tr><td>Display</td><td>model name</td><td>for a moment, what you turn: the envelope as a tiny plot (FINE), the cutoff in Hz (TIMBRE), the note (V/OCT, COARSE)</td></tr>
</table>

<h2 id="flow" class="keep">Signal flow</h2>
<p>The oscillator runs through the bit and rate reduction, the drive and the filter; the sub is added and the VCA
sets the level. One envelope, chosen with <code>ENV</code> and shaped by FINE, goes through <code>AMOD</code>, which makes two
envelopes of it: one for the filter (scaled by <code>FLT</code>) and one for the VCA (scaled by <code>VCA</code>). The envelope also moves
pitch (<code>FM</code>) and colour (<code>COL</code>).</p>
${flowSvg()}

<h2 id="mrph">The envelope: MRPH, the FINE morph</h2>
<p>With <code>ENV</code> on <code>MRPH</code> (the default), FINE walks through nine states: a 0.2 s strike with a little snap
("punch") at the start, a drum, a 0.7 s pluck, then rings, bowed and swelling notes and pads that decay for 1.3–2.7 s,
a breath and a reverse swell. Between the states it morphs smoothly. Below each plot: what the display shows while you turn
FINE, sampled at 3 ms, 40 ms, 0.2 s, 0.6 s and 1.5 s.</p>
<p>Each diagram: on the left one strike; on the right the same envelope played as eight notes (eighths at 120 BPM, a
sixteenth run, then space; the triangles are the triggers) at the default JITR 6. A new note restarts the envelope from where
it is, so fast notes overlap smoothly.</p>
${STATES.map((n, i) => envDiagram(i, n, `MRPH · FINE ${Math.round(i / 8 * 100)}%`, STATE_TEXT[i],
  [0, 1, 2, 3].map(j => mglyphs[i]['g' + j]))).join('')}

<h2 id="slots">The envelope slots (ENV)</h2>
<p>The other fifteen slots are shapes made of segments, like breakpoint envelopes: each segment runs from where the envelope is
to a level, over a time, along a curve. Ideas from the Xaoc Devices Zadar (bounces, staircases, ratchet-like claps, random and
glitch shapes) and the WMD Javelin (a hold at the top for punch, accents stacking up, looping), and a few of our own.</p>
<p>FINE sets the time scale T from 8 ms to 6 s, live, also during a note. Plotted here at T = 0.5 s. A few parts keep fixed
times (a clap's spacing, a punch's hold), so a shape keeps its character at any T. The display draws the shape at T/32, T/4,
T/2, T and 2 T. The diagrams are laid out as for MRPH: one strike, then eight notes at JITR 6.</p>
${SLOTS.slice(1).map((n, i) => { const g = glyphs.find(r => r.type === i + 1);
  return envDiagram(9 + i, n, `ENV slot ${i + 2} · T = 0.5 s${DRAWN.has(n) ? ' · drawn anew at every strike' : ''}`,
    SLOT_TEXT[n], [g.g0, g.g1, g.g2, g.g3]); }).join('')}

<h3>FINE scales the shape, not its character</h3>
<p>CLAP at three settings of FINE: the tail follows T, the four hits stay 9 ms apart.</p>
<div class="grid3">${scalePanels()}</div>


<h2 id="jitter">Jitter (JITR)</h2>
<p><code>JITR</code> (0–15, default 6) makes each strike a little different, like a hand on a drum. Nothing changes the
average sound; it only varies from note to note.</p>
<table><tr><th>Envelope</th><th>What varies per strike</th></tr>
<tr><td>MRPH</td><td>level (softer or harder), attack and decay time (a little early or late), the punch, and sometimes a
<b>stick bounce</b>: a dip of up to 50%, 3–10 ms long, right after the hit. The depth follows FINE: full just before the next
state, half on a state.</td></tr>
<tr><td>Shape slots</td><td>the level, up to 30% softer, and the time scale, ±20%. <code>BNCE</code>, <code>RAND</code> and
<code>GLTC</code> are also drawn anew at every strike, with or without jitter.</td></tr>
</table>
${legend([['env', 'no jitter'], ['jit', 'six strikes at JITR 15']])}
<div class="grid2">${jitterPanels()}</div>

<h2 id="amod">AMOD and ASYM</h2>
<p><code>AMOD</code> picks how the envelope reaches the VCA and the filter; <code>ASYM</code> (0–15) is how much. At ASYM 0
every mode passes the envelope through unchanged. AMOD works on every <code>ENV</code> slot, and each mode reacts to the
shape it gets: LAG and SLOW smear a punch but follow a gate, FOLD turns one swell into several, STEP turns a gate into a
plateau. The plots: two DRUM strikes (MRPH).</p>
${legend([['src', 'the envelope'], ['vca', 'VCA, ASYM 15'], ['flt', 'filter, ASYM 15'], ['flt-half', 'filter, ASYM 8']])}
<div class="grid2">${AMODS.map((_, i) => amodPanel(i)).join('')}</div>


<h2 id="filter">Filter, drive and sub</h2>
<p>The filter sits after the oscillator (and after <code>BITS</code>/<code>RATE</code>), before the VCA. <code>LP12</code>,
<code>BP12</code> and <code>HP12</code> are a 2-pole state-variable filter in the spirit of an SEM: round, no self-oscillation,
the bass stays full at any resonance. <code>LP24</code> is a 4-pole cascade with bass compensation and soft saturation, more
Jupiter than MS-20: it loses about 5 dB of bass at high resonance and self-oscillates in tune at <code>RESO</code> 15. The
cutoff follows the played note at half rate around middle C; <code>FLT</code> adds the filter envelope, up to 8 octaves.</p>
${legend([['r0', 'RESO 0'], ['r1', 'RESO 5'], ['r2', 'RESO 10'], ['r3', 'RESO 15']])}
<div class="grid2">${['LP12', 'LP24', 'BP12', 'HP12'].map(filterPanel).join('')}</div>
<p><b>DRIV</b> (0–15) pushes the oscillator +1 to +18 dB into a soft clipper before the filter: thicker and louder.
<b>SUB</b> (0–15) adds a sine one octave down after the filter, so the low end is there whatever the model and the filter do,
up to three quarters of full scale, through the soft clipper.</p>

<h2 id="path">COLOR paths (PATH)</h2>
<p>With the filter on, TIMBRE is the cutoff, and the COLOR knob walks a line through the model's own timbre × colour plane.
<code>PATH</code> picks the line. Each model is kept inside the part of the plane where its fundamental holds, so no setting
thins the bass out. Labels: knob position.</p>
<div class="grid4">${PATHS.map((p, i) => pathPanel(p, PATH_NAMES[i])).join('')}</div>
<p><b>LINE</b>: timbre leads, colour follows. <b>MIRR</b>: colour leads. <b>SERP</b>: serpentine, colour rises while timbre
sweeps up and down four times. <b>ANTI</b>: the other diagonal, from bright and plain to dark and coloured.</p>

<h2 id="presets">Presets and morph (SAVE, LOAD, MORF)</h2>
<p>A preset holds every menu setting of a voice (not the calibration, the marquee or the brightness; the knobs are where they
are). 99 slots, kept through firmware updates.</p>
<table><tr><th>Action</th><th>How</th></tr>
<tr><td>SAVE</td><td>Click, turn to a slot (<code>S 12</code>; <code>S*12</code> is in use and will be replaced), click to save,
back to the menu; long press leaves without saving. The CV on the FM jack is saved with it (<code>S CV</code>); at 0 V it is saved without a CV
(<code>S OK</code>), to be dialled in with LOAD only. A CV belongs to one preset. While SAVE is open, the CV loads nothing.</td></tr>
<tr><td>LOAD</td><td>Click, turn to a saved preset (<code>L 12</code>; <code>L=12</code> is tied to a CV; turning does not change the
sound), click to load it: <code>L OK</code>, instant, back to the menu. Long press leaves without loading.</td></tr>
<tr><td>CV recall</td><td>When the CV holds still for 1 ms, the preset saved nearest to it loads (within about 60 mV with the FM
knob fully clockwise; keep the knob where it was when you saved). The display shows <code>P 12</code>. It loads again only when
the CV leaves and comes back, so you can tweak the loaded sound.</td></tr>
<tr><td>MORF</td><td>A preset recalled by CV glides in over the MORF time (OFF, 0.1–10 s, default 5 s): the amounts
<code>FLT RESO FM COL VCA DRIV SUB ASYM JITR</code> move in a straight line; the switches (<code>WAVE FILT ENV AMOD PATH</code> …)
change at once. A recall mid-glide starts from where the sound is.</td></tr>
</table>
${morphPanel()}

<h2 id="menu">Menu reference</h2>
<p>In menu order. Entries marked “as stock” work as in Braids 1.x.</p>
<table><tr><th>Entry</th><th>Values</th><th>What it does</th></tr>
${MENU.map(([a, b, c]) => `<tr><td>${a}</td><td>${b}</td><td>${c}</td></tr>`).join('\n')}
</table>

<h2 id="changes" class="keep">Changes, step by step</h2>
<table><tr><th>Step</th><th>What changed</th></tr>
${STEPLOG.map(([a, b]) => `<tr><td>${a}</td><td>${b}</td></tr>`).join('\n')}
</table>
<p class="muted">Firmware files and detailed notes: <code>firmware/README.md</code>. This page:
<code>node tools/plot_docs.js</code> (see the top of the script for the data it needs).</p>
</main></body></html>
`;
fs.writeFileSync(out, html);
console.log('wrote', out, Math.round(html.length / 1024) + ' KB');

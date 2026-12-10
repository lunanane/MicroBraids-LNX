// Draws the firmware overview page: the FINE envelope states (with jittered
// strikes and the display plot), the filter responses and the reach of the
// COLOR path in the TIMBRE x COLOR plane.
//
//   test_host/morph_test test_host/envelopes.csv
//   test_host/filter_test            (writes test_host/filter_response.csv)
//   node tools/plot_overview.js firmware/step6/overview.html
const fs = require('fs');

const out = process.argv[2] || 'firmware/step6/overview.html';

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

const env = readCsv('test_host/envelopes.csv');
const flt = readCsv('test_host/filter_response.csv');

const STATES = ['STRIKE', 'DRUM', 'PLUCK', 'RING', 'BOW', 'SWELL', 'PAD',
                'BREATH', 'REVERSE'];
const STEPS = 16;  // morph_test renders 17 knob positions

// --- 14-segment glyphs, as on the module ---------------------------------
const SEG = {
  a: [5, 5, 35, 5], b: [35, 5, 35, 30], c: [35, 30, 35, 55], d: [5, 55, 35, 55],
  e: [5, 30, 5, 55], f: [5, 5, 5, 30], g: [5, 5, 20, 30], h: [20, 5, 20, 30],
  j: [35, 5, 20, 30], k: [20, 30, 35, 30], l: [20, 30, 35, 55],
  m: [20, 30, 20, 55], n: [20, 30, 5, 55], p: [5, 30, 20, 30],
};
// Glyph 0xA1 + 3 * left + right (braids/resources/characters.py).
const PLOT_GLYPHS = ['d', 'nk', 'nj', 'pl', 'pk', 'pj', 'gl', 'gk', 'a'];
const PLOT_TIMES = [12, 160, 800, 2400, 6000].map(b => b / 4000);  // s

function glyphSvg(segs, x, y, scale) {
  let s = '';
  for (const name of Object.keys(SEG)) {
    const [x1, y1, x2, y2] = SEG[name];
    const on = segs.includes(name);
    s += `<line x1="${x + x1 * scale}" y1="${y + y1 * scale}" x2="${x + x2 * scale}" y2="${y + y2 * scale}" class="${on ? 'seg-on' : 'seg-off'}"/>`;
  }
  return s;
}

function displaySvg(glyphs) {
  const w = 4 * 34 + 10, h = 58;
  let s = `<svg viewBox="0 0 ${w} ${h}" class="display" role="img" aria-label="module display">`;
  s += `<rect x="0" y="0" width="${w}" height="${h}" rx="6" class="display-bg"/>`;
  glyphs.forEach((g, i) => { s += glyphSvg(g, 8 + i * 34, 6, 0.8); });
  return s + '</svg>';
}

// Envelope value at time t (0 once the envelope has finished).
function envAt(rows, t) {
  if (t > rows[rows.length - 1].t) {
    return 0;
  }
  let best = rows[0];
  for (const r of rows) if (Math.abs(r.t - t) < Math.abs(best.t - t)) best = r;
  return best.env;
}

function plotGlyphs(rows) {
  const lv = PLOT_TIMES.map(t => {
    const v = envAt(rows, t) / 65535;
    return v > 0.6 ? 2 : (v > 0.15 ? 1 : 0);
  });
  return [0, 1, 2, 3].map(i => PLOT_GLYPHS[3 * lv[i] + lv[i + 1]]);
}

// --- Envelope small multiples ---------------------------------------------
function envelopePanel(state) {
  const k = state * STEPS / 8;
  const clean = env.filter(r => r.knob === k && r.jitter === 0);
  const W = 260, H = 120, T = 3.0;
  const x = t => 30 + (t / T) * (W - 40);
  const y = v => 10 + (1 - v / 65535) * (H - 30);
  let s = `<svg viewBox="0 0 ${W} ${H}" class="chart" role="img" aria-label="${STATES[state]} envelope">`;
  // axes: baseline and seconds ticks
  s += `<line x1="30" y1="${y(0)}" x2="${W - 10}" y2="${y(0)}" class="axis"/>`;
  for (let t = 0; t <= T; t += 0.5) {
    s += `<text x="${x(t)}" y="${H - 4}" class="tick" text-anchor="middle">${t}s</text>`;
  }
  // jittered strikes
  for (let strike = 0; strike < 6; ++strike) {
    const rows = env.filter(r => r.knob === k && r.jitter === 1 && r.strike === strike);
    if (!rows.length) continue;
    s += `<polyline class="jit" points="${rows.filter((r, i) => r.t <= T && i % 3 === 0).map(r => `${x(r.t).toFixed(1)},${y(r.env).toFixed(1)}`).join(' ')}"/>`;
  }
  s += `<polyline class="env" points="${clean.filter((r, i) => r.t <= T && i % 2 === 0).map(r => `${x(r.t).toFixed(1)},${y(r.env).toFixed(1)}`).join(' ')}"/>`;
  // display sample times
  for (const t of PLOT_TIMES) {
    if (t <= T) s += `<line x1="${x(t)}" y1="${y(65535)}" x2="${x(t)}" y2="${y(0)}" class="probe"/>`;
  }
  s += '</svg>';
  return `<figure class="panel"><figcaption><b>${STATES[state]}</b> <span>FINE ${Math.round(state / 8 * 100)}%</span></figcaption>${s}${displaySvg(plotGlyphs(clean))}</figure>`;
}

// --- Filter responses -----------------------------------------------------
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
  s += '</svg>';
  return `<figure class="panel"><figcaption><b>${type}</b> <span>cutoff 65 Hz, 1 kHz, 8.4 kHz</span></figcaption>${s}</figure>`;
}

// --- COLOR path coverage --------------------------------------------------
// The paths, read from braids/braids.cc (kColorPaths) so the page follows the firmware.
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
function dist(p, poly) {
  let best = 1e9;
  for (let i = 0; i < poly.length - 1; ++i) {
    const [ax, ay] = poly[i], [bx, by] = poly[i + 1];
    const dx = bx - ax, dy = by - ay;
    let u = ((p[0] - ax) * dx + (p[1] - ay) * dy) / (dx * dx + dy * dy);
    u = Math.max(0, Math.min(1, u));
    best = Math.min(best, Math.hypot(ax + u * dx - p[0], ay + u * dy - p[1]));
  }
  return best / 32767;
}
const N_COV = 40;
function coverage(paths) {
  let near = 0, mid = 0;
  for (let i = 0; i < N_COV; ++i) for (let j = 0; j < N_COV; ++j) {
    const p = [(i + 0.5) / N_COV * 32767, (j + 0.5) / N_COV * 32767];
    const d = Math.min(...paths.map(path => dist(p, path)));
    if (d <= 0.1) ++near;
    if (d <= 0.2) ++mid;
  }
  return [near, mid].map(n => Math.round(100 * n / (N_COV * N_COV)) + '%');
}
function corner(path, t, c) {
  return Math.round(100 * dist([t, c], path)) + '%';
}
function coveragePanel(PATH, name) {
  const S = 280, M = 34;
  const px = t => M + t / 32767 * (S - M - 10);
  const py = c => S - M + 10 - c / 32767 * (S - M - 10) - 10;
  let s = `<svg viewBox="0 0 ${S} ${S}" class="chart square" role="img" aria-label="COLOR path ${name} in the timbre x colour plane">`;
  const N = N_COV, cell = (S - M - 10) / N;
  for (let i = 0; i < N; ++i) for (let j = 0; j < N; ++j) {
    const p = [(i + 0.5) / N * 32767, (j + 0.5) / N * 32767];
    const d = dist(p, PATH);
    const cls = d <= 0.1 ? 'near' : (d <= 0.2 ? 'mid' : 'far');
    s += `<rect x="${px(i / N * 32767)}" y="${py((j + 1) / N * 32767)}" width="${cell + 0.3}" height="${cell + 0.3}" class="cov ${cls}"/>`;
  }
  s += `<polyline class="path" points="${PATH.map(([t, c]) => `${px(t)},${py(c)}`).join(' ')}"/>`;
  PATH.forEach(([t, c], i) => {
    s += `<circle cx="${px(t)}" cy="${py(c)}" r="3.5" class="knot"/>`;
    s += `<text x="${px(t) + 6}" y="${py(c) - 6}" class="tick">${i * 25}%</text>`;
  });
  s += `<text x="${(S + M) / 2}" y="${S - 6}" class="label" text-anchor="middle">oscillator TIMBRE →</text>`;
  s += `<text x="12" y="${(S - M) / 2}" class="label" text-anchor="middle" transform="rotate(-90 12 ${(S - M) / 2})">oscillator COLOR →</text>`;
  return `<figure class="panel"><figcaption><b>PATH ${name}</b></figcaption>${s}</svg></figure>`;
}

const css = `
:root { --bg:#fbfaf7; --fg:#1d1d1b; --muted:#6b6a65; --line:#d9d6cf; --panel:#ffffff;
  --env:#1f5fbf; --jit:#9fb9e3; --probe:#e0a43a; --seg-on:#ff4d3d; --seg-off:#3a2422; --disp:#140c0b;
  --near:#8fc79a; --mid:#e6ecd2; --far:#f3eee6; --r0:#9aa7b8; --r1:#5f86c0; --r2:#2b5fae; --r3:#c2462e; }
@media (prefers-color-scheme: dark) { :root:not([data-theme="light"]) {
  --bg:#141414; --fg:#ecebe7; --muted:#a3a19a; --line:#34332f; --panel:#1c1c1b;
  --env:#7fb0ff; --jit:#3c5378; --probe:#c58d2a; --near:#3f7a4a; --mid:#2c3328; --far:#1f1f1d;
  --r0:#6f7c8d; --r1:#6f98d6; --r2:#9fc0f0; --r3:#ef7a5d; } }
:root[data-theme="dark"] { --bg:#141414; --fg:#ecebe7; --muted:#a3a19a; --line:#34332f; --panel:#1c1c1b;
  --env:#7fb0ff; --jit:#3c5378; --probe:#c58d2a; --near:#3f7a4a; --mid:#2c3328; --far:#1f1f1d;
  --r0:#6f7c8d; --r1:#6f98d6; --r2:#9fc0f0; --r3:#ef7a5d; }
* { box-sizing: border-box; }
body { margin:0; background:var(--bg); color:var(--fg); font:15px/1.5 system-ui, sans-serif; }
main { max-width: 1040px; margin: 0 auto; padding: 24px 16px 48px; }
h1 { font-size: 24px; margin: 0 0 4px; } h2 { font-size: 18px; margin: 36px 0 6px; }
p { color: var(--muted); max-width: 70ch; margin: 4px 0 14px; }
.grid3 { display:grid; grid-template-columns: repeat(auto-fill, minmax(250px, 1fr)); gap: 12px; }
.grid2 { display:grid; grid-template-columns: repeat(auto-fill, minmax(290px, 1fr)); gap: 12px; }
.panel { margin:0; background:var(--panel); border:1px solid var(--line); border-radius:8px; padding:10px; }
figcaption { font-size: 13px; margin-bottom: 4px; } figcaption span { color: var(--muted); margin-left: 6px; }
.chart { width:100%; height:auto; display:block; } .square { max-width: 420px; }
.display { width: 140px; display:block; margin: 6px auto 0; }
.display-bg { fill: var(--disp); }
.seg-on { stroke: var(--seg-on); stroke-width: 3.2; stroke-linecap: round; }
.seg-off { stroke: var(--seg-off); stroke-width: 3.2; stroke-linecap: round; }
.axis { stroke: var(--muted); stroke-width: 1; } .grid { stroke: var(--line); stroke-width: 1; }
.probe { stroke: var(--probe); stroke-width: 1; stroke-dasharray: 2 3; }
.tick { fill: var(--muted); font-size: 10px; } .label { fill: var(--muted); font-size: 11px; }
.env { fill:none; stroke: var(--env); stroke-width: 2; }
.jit { fill:none; stroke: var(--jit); stroke-width: 1; }
.resp { fill:none; stroke-width: 1.5; } .r0 { stroke: var(--r0); } .r1 { stroke: var(--r1); }
.r2 { stroke: var(--r2); } .r3 { stroke: var(--r3); }
.cov.near { fill: var(--near); } .cov.mid { fill: var(--mid); } .cov.far { fill: var(--far); }
.path { fill:none; stroke: var(--fg); stroke-width: 2.5; } .knot { fill: var(--fg); }
.legend { display:flex; flex-wrap:wrap; gap: 14px; font-size: 13px; color: var(--muted); margin: 8px 0; }
.sw { display:inline-block; width: 14px; height: 4px; vertical-align: middle; margin-right: 5px; border-radius: 2px; }
table { border-collapse: collapse; font-size: 14px; margin-top: 8px; }
td, th { padding: 4px 12px 4px 0; text-align: left; border-bottom: 1px solid var(--line); }
td.n { text-align: right; font-variant-numeric: tabular-nums; }
.cov-wrap { display:flex; flex-wrap: wrap; gap: 24px; align-items: flex-start; }
`;

const html = `<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>MicroBraids-LNX step 6</title><style>${css}</style></head>
<body><main>
<h1>MicroBraids-LNX step 6</h1>
<p>Envelope states on the FINE knob, the filter, and how far the COLOR path reaches.</p>

<h2>FINE: nine envelope states</h2>
<p>Dark line: the envelope as set by FINE, no jitter. Light lines: six strikes at full jitter (JITR 15, just before the next state)
(level, timing, punch and a stick bounce at the attack/decay border vary per strike).
Below each: what the display shows while you turn FINE, sampled at the dotted lines
(3 ms, 40 ms, 0.2 s, 0.6 s, 1.5 s).</p>
<div class="legend"><span><i class="sw" style="background:var(--env)"></i>envelope</span>
<span><i class="sw" style="background:var(--jit)"></i>jittered strikes</span>
<span><i class="sw" style="background:var(--probe)"></i>display sample times</span></div>
<div class="grid3">${STATES.map((_, i) => envelopePanel(i)).join('')}</div>

<h2>Filter response</h2>
<p>Gain in dB against frequency, three cutoffs each, resonance 0, 5, 10 and 15.
LP24 at RESO 15 self-oscillates, so its line sits at the top. Since step 3 the same filters run at about half the CPU cost.</p>
<div class="legend"><span><i class="sw" style="background:var(--r0)"></i>RESO 0</span>
<span><i class="sw" style="background:var(--r1)"></i>RESO 5</span>
<span><i class="sw" style="background:var(--r2)"></i>RESO 10</span>
<span><i class="sw" style="background:var(--r3)"></i>RESO 15</span></div>
<div class="grid2">${['LP12', 'LP24', 'BP12', 'HP12'].map(filterPanel).join('')}</div>

<h2>COLOR path: which timbre/colour combinations are reachable</h2>
<p>With the filter on, the COLOR knob walks a line through the oscillator's TIMBRE &times; COLOR plane;
the menu entry PATH picks which line. One knob cannot cover a plane, but the four paths together
leave little out of reach. Labels: knob position.</p>
<div class="legend"><span><i class="sw" style="background:var(--near)"></i>within 10% of the path</span>
<span><i class="sw" style="background:var(--mid)"></i>within 20%</span></div>
<div class="grid2">${PATHS.map((p, i) => coveragePanel(p, PATH_NAMES[i])).join('')}</div>
<table><tr><th>PATH</th><th>within 10%</th><th>within 20%</th><th>corner T low C low</th><th>T low C high</th><th>T high C low</th><th>T high C high</th></tr>
${PATHS.map((p, i) => { const [a, b] = coverage([p]); return `<tr><td>${PATH_NAMES[i]}</td><td class="n">${a}</td><td class="n">${b}</td>` +
  [[0, 0], [0, 32767], [32767, 0], [32767, 32767]].map(([t, c]) => `<td class="n">${corner(p, t, c)}</td>`).join('') + '</tr>'; }).join('\n')}
<tr><td>all four (switching)</td><td class="n">${coverage(PATHS)[0]}</td><td class="n">${coverage(PATHS)[1]}</td><td colspan="4"></td></tr></table>
</main></body></html>
`;
fs.writeFileSync(out, html);
console.log('wrote', out);

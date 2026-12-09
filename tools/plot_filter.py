#!/usr/bin/env python3
# Plots test_host/filter_response.csv (written by test_host/filter_test) to a
# PNG: one panel per filter type, cutoffs C2/C5/C8, resonance 0/5/10/15.
# Usage: py -3 tools/plot_filter.py <out.png>
import csv, math, sys
from PIL import Image, ImageDraw

rows = list(csv.DictReader(open('test_host/filter_response.csv')))
types = ['LP12', 'LP24', 'BP12', 'HP12']
W, H, PAD = 560, 300, 40
img = Image.new('RGB', (W * 2, H * 2), 'white')
d = ImageDraw.Draw(img)
colors = {0: (150, 150, 150), 5: (60, 120, 200), 10: (220, 140, 30),
          15: (200, 40, 40)}
fmin, fmax, dbmin, dbmax = 10.0, 20000.0, -60.0, 30.0
for ti, t in enumerate(types):
    ox, oy = (ti % 2) * W, (ti // 2) * H
    def xy(f, db):
        x = ox + PAD + (math.log(f / fmin) / math.log(fmax / fmin)) * (W - 2 * PAD)
        db = max(dbmin, min(dbmax, db))
        y = oy + PAD / 2 + (dbmax - db) / (dbmax - dbmin) * (H - 1.5 * PAD)
        return x, y
    for db in range(-60, 31, 10):
        a, b = xy(fmin, db), xy(fmax, db)
        d.line([a, b], fill=(235, 235, 235) if db else (180, 180, 180))
        d.text((ox + 4, a[1] - 6), '%d' % db, fill='black')
    for f in [100, 1000, 10000]:
        a, b = xy(f, dbmin), xy(f, dbmax)
        d.line([a, b], fill=(225, 225, 225))
        d.text((a[0] - 10, a[1] + 2), '%gk' % (f / 1000) if f >= 1000 else '%d' % f, fill='black')
    d.text((ox + PAD + 4, oy + 4), t + '  (grey 0, blue 5, orange 10, red 15)', fill='black')
    for note in ['36', '72', '108']:
        for res in [0, 5, 10, 15]:
            pts = [xy(float(r['freq']), float(r['db'])) for r in rows
                   if r['type'] == t and r['cutoff_note'] == note and int(r['res']) == res]
            d.line(pts, fill=colors[res], width=2)
img.save(sys.argv[1])

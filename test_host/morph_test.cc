// Host check of the envelope morph, curves and the semitone quantizer.
// Build: g++ -O1 -I.. -I. test_host/morph_test.cc braids/resources.cc braids/quantizer.cc
#include <cstdio>
#include <cstdlib>
#include "braids/envelope.h"
#include "braids/envelope_morph.h"
#include "braids/quantizer.h"
#include "braids/quantizer_scales.h"
using namespace braids;

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { ++failures; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(int argc, char** argv) {
  // 2. Morph knots: position 0 and 65535 hit the corner knots, continuity.
  EnvelopeMorph m, prev;
  ComputeEnvelopeMorph(0, &m);
  CHECK(m.attack == kEnvelopeKnots[0].attack << 8 && m.decay == kEnvelopeKnots[0].decay << 8, "pos 0");
  ComputeEnvelopeMorph(65535, &m);
  CHECK(abs(m.attack - (kEnvelopeKnots[6].attack << 8)) < 300 && abs(m.decay - (kEnvelopeKnots[6].decay << 8)) < 300,
        "pos max a=%d d=%d", m.attack, m.decay);
  ComputeEnvelopeMorph(0, &prev);
  for (int pos = 16; pos < 65536; pos += 16) {
    ComputeEnvelopeMorph(pos, &m);
    CHECK(abs(m.attack - prev.attack) < 64 && abs(m.decay - prev.decay) < 64 &&
          abs(m.attack_curve - prev.attack_curve) <= 2 && abs(m.decay_curve - prev.decay_curve) <= 2,
          "jump at %d", pos);
    CHECK(m.attack >= 0 && m.attack <= 127 << 8 && m.decay >= 0 && m.decay <= 127 << 8, "range at %d", pos);
    prev = m;
  }
  // 3. Render envelopes at 7 knob positions to CSV (4 kHz block rate) and
  //    check each one rises to near full and falls to 0, monotonic per segment.
  FILE* f = argc > 1 ? fopen(argv[1], "w") : NULL;
  for (int k = 0; k <= 12; ++k) {
    uint16_t pos = k * 65535 / 12;
    ComputeEnvelopeMorph(pos, &m);
    Envelope e; e.Init();
    e.UpdateMorph(m.attack, m.decay, m.attack_curve, m.decay_curve);
    e.Trigger(ENV_SEGMENT_ATTACK);
    int peak = 0, last = 0, n = 0; bool rising = true; bool mono = true;
    for (n = 0; n < 4000 * 16; ++n) {
      int v = e.Render();
      if (f && n % 8 == 0) fprintf(f, "%d,%f,%d\n", k, n / 4000.0, v);
      if (rising && v < last) rising = false;
      if (!rising && v > last) mono = false;
      if (v > peak) peak = v;
      last = v;
      if (e.segment() == ENV_SEGMENT_DEAD) break;
    }
    CHECK(peak > 65000, "k=%d peak %d", k, peak);
    CHECK(mono, "k=%d not monotonic", k);
    CHECK(e.segment() == ENV_SEGMENT_DEAD, "k=%d never finished", k);
    printf("knob %5.2f: A=%5.1f D=%5.1f curves %+3d/%+3d  total %.3f s\n",
           pos / 65535.0, m.attack / 256.0, m.decay / 256.0, m.attack_curve, m.decay_curve, n / 4000.0);
  }
  if (f) fclose(f);
  // 4. Quantizer: semitone snap, exact notes, hysteresis.
  Quantizer q; q.Init(); q.Configure(scales[1]);
  int root = 60 << 7;
  for (int note = 24; note <= 96; ++note) {
    for (int off = -60; off <= 60; off += 10) {
      q.Process(0, root);  // jump far away first: fresh cell, no hysteresis
      int out = q.Process((note << 7) + off, root);
      CHECK(out == note << 7, "note %d off %d -> %d", note, off, out);
    }
  }
  // Hysteresis: from note 60, walking up, switch only past 60.5 + 1/8.
  q.Process(60 << 7, root);
  int switched_at = -1;
  for (int p = 60 << 7; p < 62 << 7; ++p) {
    if (q.Process(p, root) != (60 << 7)) { switched_at = p - (60 << 7); break; }
  }
  CHECK(switched_at == 81, "switch up at %d/128 (expected 81 = 5/8 + 1)", switched_at);
  // Walking back down from 61 must stay on 61 until below 61 - 5/8.
  int back_at = -1;
  for (int p = (61 << 7); p > (59 << 7); --p) {
    if (q.Process(p, root) != (61 << 7)) { back_at = (61 << 7) - p; break; }
  }
  CHECK(back_at == 81, "switch down at -%d/128", back_at);
  printf(failures ? "%d FAILURES\n" : "all checks passed\n", failures);
  return failures != 0;
}

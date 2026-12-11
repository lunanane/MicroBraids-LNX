// Host check of the envelope morph, curves and the semitone quantizer.
// Build: g++ -O1 -I. test_host/morph_test.cc braids/resources.cc braids/quantizer.cc
// Run: morph_test [envelopes.csv [asym.csv [amod.csv]]]
#include <cstdio>
#include <cstdlib>
#include "braids/envelope.h"
#include "braids/envelope_morph.h"
#include "braids/asym.h"
#include "braids/quantizer.h"
#include "braids/quantizer_scales.h"
using namespace braids;

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { ++failures; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(int argc, char** argv) {
  // 2. Morph knots: position 0 and 65535 hit the end knots, continuity.
  EnvelopeMorph m, prev;
  const int last = kNumEnvelopeKnots - 1;
  ComputeEnvelopeMorph(0, &m);
  CHECK(m.attack == kEnvelopeKnots[0].attack << 8 && m.decay == kEnvelopeKnots[0].decay << 8, "pos 0");
  ComputeEnvelopeMorph(65535, &m);
  CHECK(abs(m.attack - (kEnvelopeKnots[last].attack << 8)) < 300 &&
        abs(m.decay - (kEnvelopeKnots[last].decay << 8)) < 300,
        "pos max a=%d d=%d", m.attack, m.decay);
  ComputeEnvelopeMorph(0, &prev);
  for (int pos = 16; pos < 65536; pos += 16) {
    ComputeEnvelopeMorph(pos, &m);
    CHECK(abs(m.attack - prev.attack) < 64 && abs(m.decay - prev.decay) < 64 &&
          abs(m.attack_curve - prev.attack_curve) <= 2 && abs(m.decay_curve - prev.decay_curve) <= 2 &&
          abs(m.punch - prev.punch) <= 2 && abs(m.attack_s - prev.attack_s) <= 2,
          "jump at %d", pos);
    CHECK(m.attack >= 0 && m.attack <= 127 << 8 && m.decay >= 0 && m.decay <= 127 << 8, "range at %d", pos);
    CHECK(m.jitter_zone >= 85, "jitter zone at %d", pos);
    prev = m;
  }
  // Limits of the step3 set: decay never shorter than
  // index 36 (50 ms, only for REVERSE's cut-off), attack never above 84 (1 s).
  for (int k = 0; k < kNumEnvelopeKnots; ++k) {
    CHECK(kEnvelopeKnots[k].attack <= 84, "knot %d attack too long", k);
    CHECK(kEnvelopeKnots[k].decay >= 36, "knot %d decay too short", k);
  }
  // 3. Render envelopes along the knob to CSV (4 kHz block rate): each rises
  //    to its level and falls to 0, monotonic per segment, without jitter.
  FILE* f = argc > 1 ? fopen(argv[1], "w") : NULL;
  if (f) fprintf(f, "knob,jitter,strike,t,env\n");
  const int kSteps = 16;
  for (int k = 0; k <= kSteps; ++k) {
    uint16_t pos = k * 65535 / kSteps;
    ComputeEnvelopeMorph(pos, &m);
    Envelope e; e.Init();
    e.UpdateMorph(m.attack, m.decay, m.attack_curve, m.decay_curve,
                  m.attack_s, m.punch, 0);
    e.Trigger();
    int peak = 0, lastv = 0, n = 0; bool rising = true; bool mono = true;
    int t_peak = 0;
    for (n = 0; n < 4000 * 16; ++n) {
      int v = e.Render();
      if (f && n % 8 == 0) fprintf(f, "%d,0,0,%f,%d\n", k, n / 4000.0, v);
      if (rising && v < lastv) rising = false;
      if (!rising && v > lastv) mono = false;
      if (v > peak) { peak = v; t_peak = n; }
      // Preview (the display plot) follows the real envelope.
      if (n > 0 && n % 97 == 0) {
        int pv = e.Preview(n);
        CHECK(abs(pv - v) < 1500, "k=%d preview %d vs %d at %d", k, pv, v, n);
      }
      lastv = v;
      if (e.segment() == ENV_SEGMENT_DEAD) break;
    }
    CHECK(peak > 65000, "k=%d peak %d", k, peak);
    CHECK(mono, "k=%d not monotonic", k);
    CHECK(e.segment() == ENV_SEGMENT_DEAD, "k=%d never finished", k);
    printf("knob %5.2f: A=%5.1f D=%5.1f curves %+3d/%+3d S %2d punch %3d  peak at %.3f s, total %.3f s\n",
           pos / 65535.0, m.attack / 256.0, m.decay / 256.0, m.attack_curve, m.decay_curve,
           m.attack_s, m.punch, t_peak / 4000.0, n / 4000.0);
  }
  // Jitter: strikes differ, stay bounded, and always finish.
  for (int k = 0; k < kNumEnvelopeKnots; ++k) {
    ComputeEnvelopeMorph(k * 65535 / last, &m);
    Envelope e; e.Init();
    e.UpdateMorph(m.attack, m.decay, m.attack_curve, m.decay_curve,
                  m.attack_s, m.punch, 65535);
    int min_peak = 65535, max_peak = 0;
    for (int strike = 0; strike < 40; ++strike) {
      e.Trigger();
      int peak = 0, n;
      for (n = 0; n < 4000 * 16; ++n) {
        int v = e.Render();
        if (f && strike < 6 && n % 8 == 0)
          fprintf(f, "%d,1,%d,%f,%d\n", k * kSteps / last, strike, n / 4000.0, v);
        if (v > peak) peak = v;
        if (e.segment() == ENV_SEGMENT_DEAD) break;
      }
      CHECK(e.segment() == ENV_SEGMENT_DEAD, "jitter k=%d never finished", k);
      if (peak < min_peak) min_peak = peak;
      if (peak > max_peak) max_peak = peak;
    }
    CHECK(min_peak > 65535 * 6 / 10, "jitter k=%d level dips to %d", k, min_peak);
    CHECK(max_peak - min_peak > 4000, "jitter k=%d does not vary (%d..%d)", k, min_peak, max_peak);
  }
  // Retrigger mid-decay starts from the current level: no jump (checked
  // where the attack is long enough for a jump to mean a click).
  {
    ComputeEnvelopeMorph(36000, &m);  // BOW: a 30 ms attack
    Envelope e; e.Init();
    e.UpdateMorph(m.attack, m.decay, m.attack_curve, m.decay_curve, m.attack_s, m.punch, 0);
    e.Trigger();
    int v = 0;
    for (int n = 0; n < 2000; ++n) v = e.Render();
    e.Trigger();
    int w = e.Render();
    CHECK(w >= v && w - v < 20000, "retrigger jumps from %d to %d", v, w);
  }
  if (f) fclose(f);
  // ASYM's filter envelope lag: passes through at 0, a step arrives
  // `delay` blocks late (plus the smoother's rise), a ramp is reproduced
  // late (delay + the smoother's lag of delay / 5 blocks), and the curve
  // leaves both ends alone.
  {
    for (int delay = 0; delay <= kEnvelopeDelayMax; delay += 7) {
      EnvelopeDelay d;
      int arrived = -1;
      for (int n = 0; n < 400; ++n) {
        uint16_t in = n >= 200 ? 65535 : 0;
        uint16_t out = d.Process(in, delay);
        if (arrived < 0 && out > 32767) arrived = n;
      }
      // Half way up: the delay, then about 0.7 time constants of the
      // smoother (1 + delay / 5 blocks).
      int expected = 200 + delay + (delay ? (1 + delay / 5) * 7 / 10 : 0);
      CHECK(arrived >= expected - 3 && arrived <= expected + 3,
            "delay %d: step arrives at %d, expected %d", delay, arrived, expected);
    }
    EnvelopeDelay d;
    int worst = 0;
    for (int n = 0; n < 2000; ++n) {
      uint16_t out = d.Process(n * 30, 60);
      if (n > 200) {
        int want = (n - 60 - 12) * 30;  // delay 60, smoother lag 13 - 1
        if (abs(out - want) > worst) worst = abs(out - want);
      }
    }
    CHECK(worst <= 40, "delayed ramp off by %d", worst);
    CHECK(FilterCurve(0, 15 << 8) == 0 && FilterCurve(65535, 15 << 8) == 65535, "curve ends");
    CHECK(abs(FilterCurve(32768, 15 << 8) - 32768) < 4, "curve keeps half: %d", FilterCurve(32768, 15 << 8));
    CHECK(FilterCurve(13000, 15 << 8) < 13000 * 9 / 10 && FilterCurve(52535, 15 << 8) > 52535 + 2000,
          "curve adds contrast: %d %d", FilterCurve(13000, 15 << 8), FilterCurve(52535, 15 << 8));
    for (int y = 0; y < 65535; y += 64) {
      CHECK(FilterCurve(y + 64, 15 << 8) >= FilterCurve(y, 15 << 8), "curve not monotonic at %d", y);
    }
    // The smoother catches the peak: a 10 ms spike (a punch) still opens
    // the filter fully at the longest lag.
    {
      EnvelopeDelay dl;
      int peak = 0;
      for (int n = 0; n < 600; ++n) {
        uint16_t in = (n >= 100 && n < 140) ? 65535 : 0;
        int out = dl.Process(in, kEnvelopeDelayMax);
        if (out > peak) peak = out;
      }
      CHECK(peak > 65535 * 97 / 100, "lag loses the peak: %d", peak);
    }
    // For the envelope page's check: the filter envelope of two states at
    // three ASYM settings, from a fresh delay line.
    FILE* g = argc > 2 ? fopen(argv[2], "w") : NULL;
    if (g) {
      fprintf(g, "state,asym,n,env,filter\n");
      const int states[2] = { 0, 4 };
      for (int s = 0; s < 2; ++s) {
        for (int asym = 0; asym <= 15; asym += 7) {
          ComputeEnvelopeMorph(states[s] * 65535 / last, &m);
          Envelope e; e.Init();
          e.UpdateMorph(m.attack, m.decay, m.attack_curve, m.decay_curve,
                        m.attack_s, m.punch, 0);
          EnvelopeDelay dl;
          for (int n = 0; n < 40; ++n) dl.Process(0, asym * kEnvelopeDelayMax / 15);
          e.Trigger();
          for (int n = 0; n < 1200; ++n) {
            int v = e.Render();
            int fe = FilterCurve(dl.Process(v, asym * kEnvelopeDelayMax / 15), asym << 8);
            fprintf(g, "%d,%d,%d,%d,%d\n", states[s], asym, n, v, fe);
          }
        }
      }
      fclose(g);
    }
  }
  // AMOD: at ASYM 0 every mode passes the envelope through (SPLT to within
  // its rounding), and at ASYM 15 every mode changes something. The modes'
  // VCA and filter envelopes over two DRUM strikes go to a CSV for the
  // envelope page's check.
  {
    FILE* h = argc > 3 ? fopen(argv[3], "w") : NULL;
    if (h) fprintf(h, "mode,asym,n,env,vca,filter\n");
    const int amounts[3] = { 0, 8, 15 };
    for (int mode = 0; mode < ASYM_MODE_LAST; ++mode) {
      for (int i = 0; i < 3; ++i) {
        int asym = amounts[i];
        ComputeEnvelopeMorph(65535 / last, &m);  // DRUM
        Envelope e; e.Init();
        e.UpdateMorph(m.attack, m.decay, m.attack_curve, m.decay_curve,
                      m.attack_s, m.punch, 0);
        AsymShaper shaper;
        int off = 0, moved = 0;
        for (int n = 0; n < 3200; ++n) {
          if (n % 1600 == 0) { e.Trigger(); shaper.Trigger(); }
          int y = e.Render();
          uint16_t v, fl;
          shaper.Process(y, asym << 8, static_cast<AsymMode>(mode), &v, &fl);
          int d = abs(v - y) > abs(fl - y) ? abs(v - y) : abs(fl - y);
          if (d > off) off = d;
          if (d > 2000) ++moved;
          if (h) fprintf(h, "%d,%d,%d,%d,%d,%d\n", mode, asym, n, y, v, fl);
        }
        if (asym == 0) CHECK(off <= 2, "AMOD %d at ASYM 0 is off by %d", mode, off);
        if (asym == 15) CHECK(moved > 20, "AMOD %d at ASYM 15 hardly changes anything", mode);
      }
    }
    if (h) fclose(h);
  }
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

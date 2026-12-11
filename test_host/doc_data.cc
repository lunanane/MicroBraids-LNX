// Data for the documentation page (docs/index.html, tools/plot_docs.js),
// rendered with the firmware's own envelope classes.
//
// Build (MSVC): cl /I. test_host/doc_data.cc braids/resources.cc
// Run from the repo root: doc_data   (writes build/docs/*.csv)
//
//   shapes.csv   type,strike,t,value   every slot but MRPH at T = 0.5 s;
//                strike 0 without jitter, 1..5 at JITR 15
//   scale.csv    fine,t,value          CLAP at three T (fixed clap spacing)
//   glyphs.csv   type,g0,g1,g2,g3      the display's plot at T = 0.5 s
//   seq.csv      id,part,t,value       every envelope (id 0..8: the MRPH
//                states, 9..23: the slots PNCH..GLTC at T = 0.5 s): part 0
//                one strike, part 1 the note pattern kPattern at JITR 6
//   mglyphs.csv  state,g0,g1,g2,g3     the display's plot of the MRPH states

#include <cstdio>
#include <cstdlib>

#include "braids/envelope_shapes.h"
#include "braids/asym.h"
#include "braids/envelope_morph.h"

using namespace braids;

static int32_t FineFor(float seconds) {
  int32_t best = 0;
  float best_d = 1e9f;
  for (int32_t f = 0; f < 65536; f += 16) {
    float d = EnvelopeTime(f) / 4000.0f - seconds;
    if (d < 0) d = -d;
    if (d < best_d) { best_d = d; best = f; }
  }
  return best;
}

// The note pattern of the sequences, in seconds: eighths at 120 BPM, a
// sixteenth run, then space.
const float kPattern[8] = { 0.0f, 0.25f, 0.5f, 0.625f, 0.75f, 1.0f, 1.5f, 2.25f };
const uint32_t kSingle = 10000;  // 2.5 s
const uint32_t kSequence = 12000;  // 3 s
const uint16_t kJitr6 = 6 * 4369;

static void WriteSequences(uint32_t t) {
  FILE* f = fopen("build/docs/seq.csv", "w");
  fprintf(f, "id,part,t,value\n");
  FILE* g = fopen("build/docs/mglyphs.csv", "w");
  fprintf(g, "state,g0,g1,g2,g3\n");
  const int last = kNumEnvelopeKnots - 1;
  for (int id = 0; id < 24; ++id) {
    for (int part = 0; part < 2; ++part) {
      Envelope m;
      m.Init();
      EnvelopeShapes e;
      e.Init();
      EnvelopeMorph morph;
      ComputeEnvelopeMorph(id < 9 ? id * 65535 / last : 0, &morph);
      uint16_t jitter = part ? kJitr6 : 0;
      // As braids.cc: MRPH weighs JITR by where FINE sits.
      m.UpdateMorph(morph.attack, morph.decay, morph.attack_curve,
                    morph.decay_curve, morph.attack_s, morph.punch,
                    jitter * morph.jitter_zone >> 8);
      EnvelopeType type = static_cast<EnvelopeType>(id < 9 ? 1 : id - 8);
      if (id < 9 && part == 0) {
        static const uint16_t kTimes[5] = { 12, 160, 800, 2400, 6000 };
        int level[5];
        for (int i = 0; i < 5; ++i) {
          uint16_t v = m.Preview(kTimes[i]);
          level[i] = v > 39321 ? 2 : (v > 9830 ? 1 : 0);
        }
        fprintf(g, "%d,%d,%d,%d,%d\n", id, 3 * level[0] + level[1],
                3 * level[1] + level[2], 3 * level[2] + level[3],
                3 * level[3] + level[4]);
      }
      uint32_t length = part ? kSequence : kSingle;
      for (uint32_t n = 0, h = 0; n < length; ++n) {
        bool hit = part
            ? (h < 8 && n == static_cast<uint32_t>(kPattern[h] * 4000 + 0.5f))
            : n == 0;
        if (hit) {
          ++h;
          if (id < 9) m.Trigger(); else e.Trigger(type, jitter);
        }
        int v = id < 9 ? m.Render() : e.Render(t);
        if (n % 4 == 0) fprintf(f, "%d,%d,%.4f,%d\n", id, part, n / 4000.0, v);
      }
    }
  }
  fclose(f);
  fclose(g);
}

int main() {
  const int32_t fine = FineFor(0.5f);
  const uint32_t t = EnvelopeTime(fine);
  printf("T = %.3f s at FINE %d\n", t / 4000.0, fine);

  FILE* f = fopen("build/docs/shapes.csv", "w");
  if (!f) { printf("build/docs missing\n"); return 1; }
  fprintf(f, "type,strike,t,value\n");
  for (int type = 1; type < ENV_TYPE_LAST; ++type) {
    EnvelopeShapes e;
    e.Init();
    for (int strike = 0; strike < 6; ++strike) {
      e.Trigger(static_cast<EnvelopeType>(type), strike ? 65535 : 0);
      for (uint32_t n = 0; n < t * 4; ++n) {
        int v = e.Render(t);
        if (n % 8 == 0) fprintf(f, "%d,%d,%.4f,%d\n", type, strike, n / 4000.0, v);
      }
      // Let it die out before the next strike (STAK would climb).
      for (uint32_t n = 0; n < 40000 && type != ENV_LOOP; ++n) e.Render(t);
      if (type == ENV_LOOP) e.Init();
    }
  }
  fclose(f);

  f = fopen("build/docs/glyphs.csv", "w");
  fprintf(f, "type,g0,g1,g2,g3\n");
  for (int type = 1; type < ENV_TYPE_LAST; ++type) {
    EnvelopeShapes e;
    e.Init();
    e.Build(static_cast<EnvelopeType>(type));
    static const uint8_t kFractions[5] = { 1, 8, 16, 32, 64 };
    int level[5];
    for (int i = 0; i < 5; ++i) {
      uint16_t v = e.Preview(t * kFractions[i] >> 5, t);
      level[i] = v > 39321 ? 2 : (v > 9830 ? 1 : 0);
    }
    fprintf(f, "%d", type);
    for (int i = 0; i < 4; ++i) fprintf(f, ",%d", 3 * level[i] + level[i + 1]);
    fprintf(f, "\n");
  }
  fclose(f);

  f = fopen("build/docs/scale.csv", "w");
  fprintf(f, "seconds,t,value\n");
  const float kScales[3] = { 0.1f, 0.5f, 2.0f };
  for (int i = 0; i < 3; ++i) {
    uint32_t ts = EnvelopeTime(FineFor(kScales[i]));
    EnvelopeShapes e;
    e.Init();
    e.Trigger(ENV_CLAP, 0);
    for (uint32_t n = 0; n < ts * 2 + 400; ++n) {
      int v = e.Render(ts);
      fprintf(f, "%.1f,%.5f,%d\n", kScales[i], n / 4000.0, v);
    }
  }
  fclose(f);

  WriteSequences(t);
  printf("wrote build/docs\n");
  return 0;
}

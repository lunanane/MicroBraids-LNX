// Data for the documentation page (docs/index.html, tools/plot_docs.js),
// rendered with the firmware's own envelope classes.
//
// Build (MSVC): cl /I. test_host/doc_data.cc braids/resources.cc
// Run from the repo root: doc_data   (writes build/docs/*.csv)
//
//   shapes.csv   type,strike,t,value   every slot but MRPH at T = 0.5 s;
//                strike 0 without jitter, 1..5 at JITR 15
//   scale.csv    fine,t,value          CLAP at three T (fixed clap spacing)
//   stack.csv    t,value               STAK, hits 120 ms apart, a rest, a hit
//   amod.csv     shape,mode,t,env,vca,filter   AMOD at ASYM 15 on PNCH,
//                HUMP and GATE (T = 0.5 s), one strike
//   glyphs.csv   type,g0,g1,g2,g3      the display's plot at T = 0.5 s

#include <cstdio>
#include <cstdlib>

#include "braids/envelope_shapes.h"
#include "braids/asym.h"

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

  f = fopen("build/docs/stack.csv", "w");
  fprintf(f, "t,value,hit\n");
  {
    EnvelopeShapes e;
    e.Init();
    const uint32_t kHits[7] = { 0, 480, 960, 1440, 1920, 2400, 8000 };
    for (uint32_t n = 0, h = 0; n < 10000; ++n) {
      int hit = 0;
      if (h < 7 && n == kHits[h]) {
        e.Trigger(ENV_STACK, 0);
        ++h;
        hit = 1;
      }
      int v = e.Render(t);
      if (n % 4 == 0 || hit) fprintf(f, "%.4f,%d,%d\n", n / 4000.0, v, hit);
    }
  }
  fclose(f);

  f = fopen("build/docs/amod.csv", "w");
  fprintf(f, "shape,mode,t,env,vca,filter\n");
  const EnvelopeType kShapes[3] = { ENV_PUNCH, ENV_HUMP, ENV_GATE };
  for (int s = 0; s < 3; ++s) {
    for (int mode = 0; mode < ASYM_MODE_LAST; ++mode) {
      EnvelopeShapes e;
      e.Init();
      AsymShaper shaper;
      e.Trigger(kShapes[s], 0);
      shaper.Trigger();
      for (uint32_t n = 0; n < t * 2; ++n) {
        uint16_t y = e.Render(t);
        uint16_t v, fl;
        shaper.Process(y, 15 << 8, static_cast<AsymMode>(mode), &v, &fl);
        if (n % 4 == 0) {
          fprintf(f, "%d,%d,%.4f,%d,%d,%d\n", kShapes[s], mode, n / 4000.0, y, v, fl);
        }
      }
    }
  }
  fclose(f);
  printf("wrote docs/data\n");
  return 0;
}

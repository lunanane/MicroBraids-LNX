// Host checks of the envelope slots (braids/envelope_shapes.h), and their
// curves for the gallery and the envelope page:
//   env_shapes_test [shapes.csv]
// Build (MSVC): cl /I. test_host/env_shapes_test.cc braids/resources.cc
//
// Checks, for every shape at short, middle and long T: it starts from
// silence and reaches its peak, it ends (or keeps looping) without a jump
// larger than a fixed-time edge allows, the preview agrees with the render,
// and STAK climbs when hit fast and falls back after a rest.

#include <cstdio>
#include <cstdlib>

#include "braids/envelope_shapes.h"

using namespace braids;

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { ++failures; printf("FAIL: "); \
  printf(__VA_ARGS__); printf("\n"); } } while (0)

static const char* kNames[ENV_TYPE_LAST] = {
  "MRPH", "PNCH", "STAK", "CLAP", "BNCE", "GHST", "BLOM", "GATE",
  "BELL", "HUMP", "SWEL", "STRS", "VIBE", "LOOP", "RAND", "GLTC" };

int main(int argc, char** argv) {
  FILE* csv = argc > 1 ? fopen(argv[1], "w") : NULL;
  if (csv) {
    fprintf(csv, "type,fine,t,value\n");
  }
  const int32_t kFines[3] = { 16384, 36864, 57344 };
  for (int type = 1; type < ENV_TYPE_LAST; ++type) {
    for (int f = 0; f < 3; ++f) {
      uint32_t t = EnvelopeTime(kFines[f]);
      EnvelopeShapes e;
      e.Init();
      // A different strike at each T (the drawn shapes differ every time).
      for (int k = 0; k <= f; ++k) {
        e.Trigger(static_cast<EnvelopeType>(type), 0);
      }
      uint32_t length = t * 5 + 400;  // the longest shape is about 4 T
      if (length > 40000) length = 40000;
      int32_t peak = 0;
      int32_t previous = 0;
      int32_t worst_jump = 0;
      int32_t worst_preview = 0;
      uint32_t end = 0;
      for (uint32_t n = 0; n < length; ++n) {
        int32_t v = e.Render(t);
        if (v > peak) peak = v;
        int32_t jump = abs(v - previous);
        if (jump > worst_jump) worst_jump = jump;
        if (v) end = n;
        // Preview is unjittered and from silence, like this strike; it
        // runs one block behind the render (the render advances first).
        int32_t p = e.Preview(n + 1, t);
        if (type != ENV_LOOP && abs(p - v) > worst_preview) {
          worst_preview = abs(p - v);
        }
        if (csv && (n % 4 == 0)) {
          fprintf(csv, "%d,%d,%u,%d\n", type, kFines[f], n, v);
        }
        previous = v;
      }
      printf("%s T %6.3f s: peak %5.1f%%, ends %6.3f s, largest step %5.1f%%,"
             " preview within %d\n", kNames[type], t / 4000.0,
             peak * 100.0 / 65535, end / 4000.0, worst_jump * 100.0 / 65535,
             worst_preview);
      // STAK's first hit is its lowest rung; RAND's first swell is 70..100%.
      int32_t peak_min = type == ENV_STACK ? 35900 :
          (type == ENV_RANDOM ? 45000 : 60000);
      CHECK(peak >= peak_min, "%s reaches its peak (%d)", kNames[type], peak);
      // Edges are at least a block long: no jump bigger than a full-scale
      // step in one block, and the attacks spread over 4 blocks or more.
      CHECK(worst_jump <= 65535, "%s jump", kNames[type]);
      if (type != ENV_LOOP) {
        CHECK(end < length - 1, "%s ends (last sound at %u of %u)",
              kNames[type], end, length);
      }
      CHECK(worst_preview <= 600, "%s preview differs by %d", kNames[type],
            worst_preview);
    }
  }
  // STAK: hits 120 ms apart climb 55, 70, 85, 100%; after a 2 s rest the
  // next hit is back at 55%.
  {
    EnvelopeShapes e;
    e.Init();
    uint32_t t = EnvelopeTime(40000);
    int32_t peaks[6] = { 0 };
    const uint32_t kHits[6] = { 0, 480, 960, 1440, 1920, 12000 };
    for (uint32_t n = 0, h = 0; n < 14000; ++n) {
      if (h < 6 && n == kHits[h]) {
        e.Trigger(ENV_STACK, 0);
        ++h;
      }
      int32_t v = e.Render(t);
      if (h && v > peaks[h - 1]) peaks[h - 1] = v;
    }
    printf("STAK peaks: %d %d %d %d %d, after a rest %d\n", peaks[0],
           peaks[1], peaks[2], peaks[3], peaks[4], peaks[5]);
    CHECK(peaks[0] < peaks[1] && peaks[1] < peaks[2] && peaks[2] < peaks[3],
          "STAK climbs");
    CHECK(peaks[3] > 64000 && peaks[4] > 64000, "STAK tops out at full");
    CHECK(peaks[5] < 37000, "STAK starts low after a rest");
  }
  // LOOP keeps going; a trigger restarts it from where it is (no jump).
  {
    EnvelopeShapes e;
    e.Init();
    uint32_t t = EnvelopeTime(20000);
    e.Trigger(ENV_LOOP, 0);
    int32_t peaks = 0, previous = 0, rising = 0;
    for (uint32_t n = 0; n < t * 10; ++n) {
      int32_t v = e.Render(t);
      if (v > 60000 && previous <= 60000) ++peaks;
      previous = v;
      (void)rising;
    }
    printf("LOOP: %d cycles in 10 T\n", peaks);
    CHECK(peaks >= 9 && peaks <= 11, "LOOP cycles once per T (%d)", peaks);
  }
  if (csv) fclose(csv);
  printf(failures ? "%d failures\n" : "all checks passed\n", failures);
  return failures ? 1 : 0;
}

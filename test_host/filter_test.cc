// Host checks for braids/filter.h: frequency response, stability, self-
// oscillation. Build from the repo root:
//   g++ -O1 -I. -Itest_host test_host/filter_test.cc -o test_host/filter_test
// Writes test_host/filter_response.csv for tools/plot_filter.py.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "braids/filter.h"
#include "test_host/filter_reference.h"

using namespace braids;

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { ++failures; printf("FAIL: "); \
  printf(__VA_ARGS__); printf("\n"); } } while (0)

const double kFs = 96000.0;
const size_t kBlock = 24;

double NoteHz(double note) { return 440.0 * pow(2.0, (note - 69.0) / 12.0); }

// Gain in dB of a sine, by default small (amplitude 300, below the limiter, so
// resonant peaks are measured, not clipped). Stopband checks use a loud one.
double GainDb(FilterType type, int32_t note, int res, double freq,
              double amp = 300.0) {
  Filter f;
  f.Init();
  int16_t buf[kBlock];
  double phase = 0.0;
  size_t settle = (size_t)(kFs * 0.25);
  size_t measure = (size_t)(kFs * 0.1);
  double peak = 0.0;
  for (size_t n = 0; n < settle + measure; n += kBlock) {
    for (size_t i = 0; i < kBlock; ++i) {
      buf[i] = (int16_t)(amp * sin(phase));
      phase += 2 * M_PI * freq / kFs;
    }
    f.Process(type, note, res << 8, buf, kBlock);
    if (n >= settle) {
      for (size_t i = 0; i < kBlock; ++i) {
        if (fabs((double)buf[i]) > peak) peak = fabs((double)buf[i]);
      }
    }
  }
  return 20.0 * log10(peak / amp + 1e-9);
}

int main() {
  const char* names[] = { "LP12", "LP24", "BP12", "HP12" };
  FILE* csv = fopen("test_host/filter_response.csv", "w");
  fprintf(csv, "type,cutoff_note,res,freq,db\n");
  for (int t = 0; t < 4; ++t) {
    for (int note = 36; note <= 108; note += 36) {
      for (int res = 0; res <= 15; res += 5) {
        for (double fn = 12; fn <= 132; fn += 1.0) {
          double hz = NoteHz(fn);
          double db = GainDb((FilterType)t, note << 7, res, hz);
          fprintf(csv, "%s,%d,%d,%.2f,%.2f\n", names[t], note, res, hz, db);
        }
      }
    }
  }
  fclose(csv);

  // Passband / stopband / cutoff checks at middle C.
  int c = 60 << 7;
  double fc = NoteHz(60);
  CHECK(fabs(GainDb(FILTER_LP12, c, 0, fc / 16)) < 0.5, "LP12 passband");
  CHECK(GainDb(FILTER_LP12, c, 0, fc * 8, 20000) < -33, "LP12 -12dB/oct stopband");
  CHECK(GainDb(FILTER_LP24, c, 0, fc * 8, 20000) < -60, "LP24 -24dB/oct stopband");
  CHECK(GainDb(FILTER_HP12, c, 0, fc / 8, 20000) < -33, "HP12 stopband");
  CHECK(fabs(GainDb(FILTER_HP12, c, 0, fc * 16)) < 0.6, "HP12 passband");
  CHECK(fabs(GainDb(FILTER_BP12, c, 15, fc)) < 1.0, "BP12 unity at peak");
  // Resonance peak sits on the cutoff and is strong.
  double at = GainDb(FILTER_LP12, c, 15, fc);
  double below = GainDb(FILTER_LP12, c, 15, fc / 1.5);
  double above = GainDb(FILTER_LP12, c, 15, fc * 1.5);
  CHECK(at > 15 && at > below + 6 && at > above + 6,
        "LP12 resonant peak at cutoff (%.1f %.1f %.1f)", below, at, above);
  // Bass at high resonance: SEM keeps it, 4-pole loses at most ~7 dB
  // (resonance 13: at 15 it self-oscillates, which swamps the reading).
  double bass2 = GainDb(FILTER_LP12, c, 15, fc / 16);
  double bass4 = GainDb(FILTER_LP24, c, 13, fc / 16);
  printf("bass at high resonance: LP12 %.1f dB, LP24 %.1f dB\n", bass2, bass4);
  CHECK(fabs(bass2) < 0.5, "LP12 bass kept");
  CHECK(bass4 > -7.5, "LP24 bass compensation");
  // Tuning: the 4-pole resonant peak is within a semitone of the cutoff.
  for (int note = 36; note <= 108; note += 24) {
    double best = -1e9, best_fn = 0;
    for (double fn = note - 4; fn <= note + 4; fn += 0.125) {
      double db = GainDb(FILTER_LP24, note << 7, 13, NoteHz(fn));
      if (db > best) { best = db; best_fn = fn; }
    }
    CHECK(fabs(best_fn - note) < 1.0, "LP24 peak at note %d is at %.2f",
          note, best_fn);
  }

  // Full-scale level through an open filter: limiter costs < 2 dB.
  {
    Filter f; f.Init();
    int16_t buf[kBlock]; double phase = 0, peak = 0;
    for (size_t n = 0; n < kFs / 4; n += kBlock) {
      for (size_t i = 0; i < kBlock; ++i) {
        buf[i] = (int16_t)(32000.0 * sin(phase)); phase += 2 * M_PI * 100 / kFs;
      }
      f.Process(FILTER_LP12, 120 << 7, 0, buf, kBlock);
      if (n > kFs / 8) for (size_t i = 0; i < kBlock; ++i)
        if (fabs((double)buf[i]) > peak) peak = fabs((double)buf[i]);
    }
    printf("full-scale sine through open LP12: %.1f dB\n",
           20 * log10(peak / 32000.0));
    CHECK(peak > 32000 * 0.79, "limiter costs less than 2 dB at full scale");
  }

  // Self-oscillation: LP24 at resonance 15 rings on with no input, bounded.
  {
    Filter f; f.Init();
    int16_t buf[kBlock];
    double peak_late = 0;
    int crossings = 0; int16_t prev = 0;
    for (size_t n = 0; n < kFs; n += kBlock) {
      for (size_t i = 0; i < kBlock; ++i) buf[i] = (n == 0 && i == 0) ? 20000 : 0;
      f.Process(FILTER_LP24, 69 << 7, 15 << 8, buf, kBlock);
      if (n > kFs / 2) for (size_t i = 0; i < kBlock; ++i) {
        if (fabs((double)buf[i]) > peak_late) peak_late = fabs((double)buf[i]);
        if ((prev < 0) != (buf[i] < 0)) ++crossings;
        prev = buf[i];
      }
    }
    double hz = crossings / 2.0 / 0.5;
    printf("LP24 self-oscillation: amplitude %.0f, %.1f Hz (A4 = 440)\n",
           peak_late, hz);
    CHECK(peak_late > 5000, "LP24 self-oscillates at full resonance");
    CHECK(fabs(12 * log2(hz / 440.0)) < 1.0, "self-oscillation in tune");
  }
  // SEM-style 2-pole never self-oscillates.
  {
    Filter f; f.Init();
    int16_t buf[kBlock];
    double peak_late = 0;
    for (size_t n = 0; n < kFs; n += kBlock) {
      for (size_t i = 0; i < kBlock; ++i) buf[i] = (n == 0 && i == 0) ? 20000 : 0;
      f.Process(FILTER_LP12, 69 << 7, 15 << 8, buf, kBlock);
      if (n > kFs / 2) for (size_t i = 0; i < kBlock; ++i)
        if (fabs((double)buf[i]) > peak_late) peak_late = fabs((double)buf[i]);
    }
    CHECK(peak_late < 2, "LP12 decays (%.0f)", peak_late);
  }

  // Stability: full-scale noise and square waves, every type, resonance and
  // cutoff, with the cutoff jumping every block. Output must stay finite and
  // the state must recover to silence.
  srand(1);
  for (int t = 0; t < 4; ++t) {
    for (int res = 0; res <= 15; ++res) {
      Filter f; f.Init();
      int16_t buf[kBlock];
      for (int b = 0; b < 4000; ++b) {
        for (size_t i = 0; i < kBlock; ++i)
          buf[i] = (b & 64) ? ((rand() & 1) ? 32767 : -32768)
                            : (int16_t)((rand() & 0xffff) - 32768);
        int32_t note = (rand() % (kFilterMaxNote + 2000)) - 1000;
        f.Process((FilterType)t, note, res << 8, buf, kBlock);
      }
      double tail = 0;
      for (int b = 0; b < 8000; ++b) {
        memset(buf, 0, sizeof(buf));
        f.Process((FilterType)t, 100 << 7, res << 8, buf, kBlock);
        if (b > 7000) for (size_t i = 0; i < kBlock; ++i)
          if (fabs((double)buf[i]) > tail) tail = fabs((double)buf[i]);
      }
      bool may_ring = (t == FILTER_LP24 && res >= 14);
      CHECK(may_ring || tail < 2, "%s res %d settles (tail %.0f)",
            names[t], res, tail);
    }
  }


  // The step3 filter against step2's (test_host/filter_reference.h): saws
  // and squares at many pitches, every type, resonance and cutoff, with a
  // slow cutoff sweep. The difference (step2 had a soft saturator on the
  // 2-pole input, which step3 drops) must stay well below the signal.
  {
    double worst = -200;
    const char* worst_at = "";
    static char worst_buf[64];
    for (int t = 0; t < 4; ++t) {
      for (int res = 0; res <= 15; res += 3) {
        for (int note = 30; note <= 120; note += 15) {
          for (int wave = 0; wave < 2; ++wave) {
            Filter f; f.Init();
            braids_ref::Filter r; r.Init();
            int16_t a[kBlock], b[kBlock];
            double phase = 0, err = 0, sig = 0;
            for (int blk = 0; blk < 2000; ++blk) {
              for (size_t i = 0; i < kBlock; ++i) {
                phase += 110.0 / kFs;
                if (phase >= 1) phase -= 1;
                int16_t s = wave ? (phase < 0.5 ? 24000 : -24000)
                                 : (int16_t)(48000 * phase - 24000);
                a[i] = b[i] = s;
              }
              int32_t n = (note << 7) + (int32_t)(600 * sin(blk * 0.01));
              f.Process((FilterType)t, n, res << 8, a, kBlock);
              r.Process((FilterType)t, n, res, b, kBlock);
              if (blk > 200) for (size_t i = 0; i < kBlock; ++i) {
                double d = (double)a[i] - b[i];
                err += d * d;
                sig += (double)b[i] * b[i];
              }
            }
            double db = 10 * log10((err + 1) / (sig + 1));
            if (db > worst) {
              worst = db;
              snprintf(worst_buf, sizeof(worst_buf), "%s res %d note %d %s",
                       names[t], res, note, wave ? "square" : "saw");
              worst_at = worst_buf;
            }
          }
        }
      }
    }
    printf("step3 vs step2 filter: largest difference %.1f dB below the "
           "signal (%s)\n", -worst, worst_at);
    CHECK(worst < -30, "step3 filter matches step2");
  }
  printf(failures ? "%d FAILURES\n" : "all filter checks pass\n", failures);
  return failures ? 1 : 0;
}

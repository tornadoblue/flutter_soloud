// P125 — a held looped note through SoLoud's REAL mixer (null backend, no
// audio device), entered as soundfont_kit enters it: playScheduled with the
// loop's exact frame offsets (and, for comparison, the seconds-based loop
// points of setLoopPoint). Run by test/run_loop_seam_test.sh; Bandsterr
// builds the same file against its resolved copy of this package (its P125
// pin test). Synthesized samples only.
//
// Two measurements, one line each:
//   seam <mode> <resampler> <scale> <max step> <slope bound>
//     A 44.1 kHz sample on a 48 kHz engine: a pre-roll at another pitch,
//     then a sine whose loop is exactly 40 periods. Twenty loop passes; the
//     largest step between output samples against the sine's own slope
//     (a seam that is not continuous steps far beyond it).
//   landing <loop start> <bad transitions> <transitions>
//     A ramp whose values are their own frame index, played at the source
//     rate through the POINT resampler (output = input): every decoded
//     frame must follow its predecessor (+1, or loop end -> loop start).
//     The loop start is one that frame -> seconds -> floor lands one early.
// `--check` exits 1 on any failure (the fork's test); without it, it prints.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "soloud.h"
#include "soloud_wav.h"

namespace {

const double kPi = 3.14159265358979323846;

void start(SoLoud::Soloud &engine, SoLoud::Wav &wav, bool frames, double scale,
           unsigned ls, unsigned le, float srcRate) {
  if (frames) {
    engine.playScheduled(0.0, wav, 1.0f, 0.0f, 0, (float)scale, true, 0.0, 0.0,
                         ls, le);
    return;
  }
  SoLoud::handle h = engine.play(wav, 1.0f, 0.0f, true);
  engine.setRelativePlaySpeed(h, (float)scale);
  engine.setLoopPoint(h, (double)ls / srcRate);
  engine.setLoopEndPoint(h, (double)le / srcRate);
  engine.setLooping(h, true);
  engine.setPause(h, false);
}

std::vector<float> render(SoLoud::Soloud &engine, unsigned frames) {
  std::vector<float> out(frames * 2);
  for (unsigned at = 0; at < frames; at += 512) {
    const unsigned c = frames - at < 512 ? frames - at : 512;
    engine.mix(out.data() + at * 2, c);
  }
  return out;
}

// The largest step and the slope bound; false when the step breaks it.
bool seam(bool frames, unsigned resampler, double scale) {
  const unsigned srcRate = 44100, outRate = 48000;
  const unsigned period = 100, pre = 1000, cycles = 40, tail = 300;
  const unsigned ls = pre, le = pre + period * cycles, n = le + tail;
  std::vector<float> x(n);
  for (unsigned i = 0; i < n; i++) {
    x[i] = i < pre ? 0.3f * (float)sin(2 * kPi * i / 77.0)
                   : 0.5f * (float)sin(2 * kPi * (i - pre) / period);
  }
  SoLoud::Soloud engine;
  engine.init(SoLoud::Soloud::CLIP_ROUNDOFF, SoLoud::Soloud::NULLDRIVER,
              outRate, 512, 2);
  engine.setMainResampler(resampler);
  SoLoud::Wav wav;
  wav.loadRawWave(x.data(), n, (float)srcRate, 1, true, false);
  start(engine, wav, frames, scale, ls, le, (float)srcRate);
  const double outPerSrc = (double)outRate / srcRate / scale;
  const unsigned total = (unsigned)((pre + 20.0 * (le - ls)) * outPerSrc);
  const std::vector<float> out = render(engine, total + 1024);
  // From two periods into the loop to the twentieth pass.
  const unsigned from = (unsigned)((pre + 2 * period) * outPerSrc);
  float peak = 0, step = 0;
  for (unsigned i = from; i < total; i++) {
    peak = fmaxf(peak, fabsf(out[i * 2]));
    step = fmaxf(step, fabsf(out[i * 2] - out[(i - 1) * 2]));
  }
  const double bound = peak * 2 * kPi * (srcRate * scale / period) / outRate;
  engine.deinit();
  printf("seam %s %u %.4f %.5f %.5f\n", frames ? "frames" : "seconds",
         resampler, scale, step, bound);
  // 2 % for the interpolation's own error on a sampled sine.
  return peak > 0.1f && step <= bound * 1.02 + 1e-4;
}

bool landing() {
  const float rate = 44100.0f;
  // The first loop start from 1000 whose frame -> seconds -> floor (the
  // seconds the loop helper seeks to, WavInstance::seek's floor) is early.
  unsigned ls = 1000;
  while ((unsigned)floor(rate * ((double)ls / rate)) == ls) ls++;
  const unsigned le = ls + 997, n = le + 64;
  std::vector<float> x(n);
  for (unsigned i = 0; i < n; i++) x[i] = (float)(i + 1) / (float)(2 * n);
  SoLoud::Soloud engine;
  engine.init(0, SoLoud::Soloud::NULLDRIVER, (unsigned)rate, 512, 2);
  engine.setMainResampler(SoLoud::Soloud::RESAMPLER_POINT);
  SoLoud::Wav wav;
  wav.loadRawWave(x.data(), n, rate, 1, true, false);
  start(engine, wav, true, 1.0, ls, le, rate);
  const unsigned total = ls + 20 * (le - ls);
  const std::vector<float> out = render(engine, total + 1024);
  // The gain (pan law, post-clip scaler) from the ramp's own slope before
  // the loop: 100 frames apart.
  unsigned a = 0;
  while (a < ls && out[a * 2] == 0.0f) a++;
  const double g = (out[(a + 100) * 2] - out[a * 2]) / (100.0 / (2 * n));
  unsigned bad = 0, checked = 0;
  long prev = -1;
  for (unsigned i = a; i < total; i++) {
    const long idx = lround(out[i * 2] / g * (2 * n)) - 1;
    if (prev >= 0) {
      const long want = prev + 1 == (long)le ? (long)ls : prev + 1;
      if (idx != want) bad++;
      checked++;
    }
    prev = idx;
  }
  engine.deinit();
  printf("landing %u %u %u\n", ls, bad, checked);
  return bad == 0 && checked > 0;
}

}  // namespace

int main(int argc, char **argv) {
  const bool check = argc > 1 && !strcmp(argv[1], "--check");
  bool ok = true;
  const double scales[] = {1.0, 1.0594631, 0.8908987, 1.4983071, 0.5, 2.0};
  for (const bool frames : {true, false}) {
    for (const unsigned r : {(unsigned)SoLoud::Soloud::RESAMPLER_LINEAR,
                             (unsigned)SoLoud::Soloud::RESAMPLER_CATMULLROM}) {
      for (const double s : scales) ok = seam(frames, r, s) && ok;
    }
  }
  ok = landing() && ok;
  if (check && !ok) {
    fprintf(stderr, "loop seam: FAILED\n");
    return 1;
  }
  return 0;
}

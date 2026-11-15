// flutter_soloud local patch (out of memory refused): a sound too big for the
// heap that remains is REFUSED (OUT_OF_MEMORY), never an abort of the module
// or a write through a null pointer, and what was playing plays on. Built
// for wasm with a small heap by test/run_oom_load_test.sh (where a failed
// allocation is real: malloc answers 0 at the heap's limit) and run under
// node. Synthesized audio only.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "soloud.h"
#include "soloud_wav.h"

static std::vector<unsigned char> wav16(unsigned frames, unsigned rate) {
  const unsigned data = frames * 2;
  std::vector<unsigned char> out(44 + data, 0);
  auto put32 = [&](unsigned at, unsigned v) { memcpy(&out[at], &v, 4); };
  auto put16 = [&](unsigned at, unsigned short v) { memcpy(&out[at], &v, 2); };
  memcpy(&out[0], "RIFF", 4); put32(4, 36 + data); memcpy(&out[8], "WAVE", 4);
  memcpy(&out[12], "fmt ", 4); put32(16, 16); put16(20, 1); put16(22, 1);
  put32(24, rate); put32(28, rate * 2); put16(32, 2); put16(34, 16);
  memcpy(&out[36], "data", 4); put32(40, data);
  for (unsigned i = 0; i < frames; i++) {
    const short v = (short)(8000 * sin(2 * 3.14159265358979 * 441.0 * i / rate));
    memcpy(&out[44 + 2 * i], &v, 2);
  }
  return out;
}

static float level(SoLoud::Soloud &engine) {
  std::vector<float> out(2048 * 2);
  engine.mix(out.data(), 2048);
  float peak = 0;
  for (float v : out) peak = fmaxf(peak, fabsf(v));
  return peak;
}

int main() {
  SoLoud::Soloud engine;
  engine.init(SoLoud::Soloud::CLIP_ROUNDOFF, SoLoud::Soloud::NULLDRIVER, 44100,
              512, 2);
  // What plays first: a small looping sine.
  std::vector<unsigned char> small = wav16(44100, 44100);
  SoLoud::Wav playing;
  const SoLoud::result a = playing.loadMem(small.data(), small.size(), false, false);
  SoLoud::handle h = engine.play(playing);
  engine.setLooping(h, true);
  const float before = level(engine);
  // Then one too big: ~48 MB of 16-bit PCM decodes to ~96 MB of floats, past
  // the 128 MB heap with the file itself in it.
  std::vector<unsigned char> big = wav16(24u * 1024 * 1024, 44100);
  SoLoud::Wav tooBig;
  const SoLoud::result b = tooBig.loadMem(big.data(), big.size(), false, false);
  big.clear();
  big.shrink_to_fit();
  const float after = level(engine);
  printf("small %d, big %d (OUT_OF_MEMORY is %d), level before %.3f, after %.3f\n",
         a, b, SoLoud::OUT_OF_MEMORY, before, after);
  const bool ok = a == SoLoud::SO_NO_ERROR && b == SoLoud::OUT_OF_MEMORY &&
                  before > 0.05f && after > 0.05f;
  printf(ok ? "oom load: ok\n" : "oom load: FAILED\n");
  engine.deinit();
  return ok ? 0 : 1;
}

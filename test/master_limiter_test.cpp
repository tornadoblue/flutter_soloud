// Standalone correctness tests for Bandsterr's master safety limiter
// (src/filters/master_limiter.cpp). Its golden is Bandsterr's Dart
// `MasterLimiter`; the expected values here are that golden's formula.
//
//   ./test/run_master_limiter_test.sh
//
// SoLoud base classes are stubbed below (as in limiter_test.cpp) so the
// filter runs without the engine.

#include "../src/filters/master_limiter.h"
#include "../src/soloud/include/soloud_filter.h"
#include "../src/soloud/include/soloud_fader.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

// ---- SoLoud stubs ---------------------------------------------------------
// Minimal symbol implementations so the linker is happy without pulling in
// the rest of the SoLoud engine. None of these stubs are exercised by the
// limiter beyond what's noted.

namespace SoLoud {

Fader::Fader() {
    mFrom = 0; mTo = 0; mDelta = 0;
    mTime = 0; mStartTime = 0; mEndTime = 0;
    mCurrent = 0; mActive = 0;
}
void Fader::setLFO(float, float, time, time) {}
void Fader::set(float, float, time, time) {}
float Fader::get(time) { return mCurrent; }

FilterInstance::FilterInstance() {
    mNumParams = 0;
    mParamChanged = 0;
    mParam = nullptr;
    mParamFader = nullptr;
}
FilterInstance::~FilterInstance() {
    delete[] mParam;
    delete[] mParamFader;
}
result FilterInstance::initParams(int aNumParams) {
    mNumParams = (unsigned int)aNumParams;
    mParam = new float[aNumParams];
    mParamFader = new Fader[aNumParams];
    for (int i = 0; i < aNumParams; ++i) mParam[i] = 0.0f;
    return 0;
}
void FilterInstance::updateParams(time) {}
void FilterInstance::filter(float*, unsigned int, unsigned int, unsigned int, float, time) {}
void FilterInstance::filterChannel(float*, unsigned int, float, time, unsigned int, unsigned int) {}
float FilterInstance::getFilterParameter(unsigned int aId) { return mParam[aId]; }
void FilterInstance::setFilterParameter(unsigned int aId, float aValue) { mParam[aId] = aValue; }
void FilterInstance::fadeFilterParameter(unsigned int, float, time, time) {}
void FilterInstance::oscillateFilterParameter(unsigned int, float, float, time, time) {}

Filter::Filter() {}
Filter::~Filter() {}
int Filter::getParamCount() { return 0; }
const char* Filter::getParamName(unsigned int) { return ""; }
unsigned int Filter::getParamType(unsigned int) { return FLOAT_PARAM; }
float Filter::getParamMax(unsigned int) { return 0; }
float Filter::getParamMin(unsigned int) { return 0; }

} // namespace SoLoud

// ---- Test harness ---------------------------------------------------------

static int g_failures = 0;
static int g_assertions = 0;

#define EXPECT(cond, fmt, ...) do { \
    g_assertions++; \
    if (!(cond)) { \
        g_failures++; \
        std::fprintf(stderr, "  FAIL [%s:%d] " fmt "\n", __FILE__, __LINE__, ##__VA_ARGS__); \
    } \
} while (0)

constexpr float SR = 48000.0f;
constexpr float CEIL = MASTER_LIMITER_DEFAULT_CEILING;

struct Rig {
    MasterLimiter parent;
    MasterLimiterInstance* inst;
    Rig() { inst = static_cast<MasterLimiterInstance*>(parent.createInstance()); }
    ~Rig() { delete inst; }
    // Planar: channel ch at [ch * frames, + frames).
    void run(float* buf, unsigned int frames, unsigned int channels) {
        inst->filter(buf, frames, frames, channels, SR, 0.0);
    }
};

// A deterministic LCG so the fixtures need no <random> state.
static unsigned int g_seed = 12345u;
static float noise() {
    g_seed = g_seed * 1664525u + 1013904223u;
    return ((g_seed >> 8) / 16777216.0f) * 2.0f - 1.0f;
}

// The ceiling literal is the float32 of 10^(-0.1/20) and lies ABOVE the
// double, so a sample stored at the float ceiling is not over it.
static void testCeilingLiteral() {
    std::printf("Test: the ceiling literal is the float32 of -0.1 dBFS\n");
    const double d = std::pow(10.0, -0.1 / 20.0);
    EXPECT(CEIL == (float)d, "ceiling %.9f != float(%.12f)", CEIL, d);
    EXPECT((double)CEIL > d, "the float ceiling lies above the double");
}

// A signal brick-walled AT the ceiling (never over it) is untouched, bit
// for bit.
static void testBrickWalledBitExact() {
    std::printf("Test: a brick-walled master comes out bit-exact\n");
    Rig rig;
    constexpr unsigned int F = 48000, C = 2;
    std::vector<float> buf(F * C);
    for (unsigned int i = 0; i < F; ++i)
        for (unsigned int ch = 0; ch < C; ++ch) {
            float v = 1.6f * std::sin(2.0f * (float)M_PI * 110.0f * i / SR + ch) +
                      0.4f * noise();
            if (v > CEIL) v = CEIL;
            if (v < -CEIL) v = -CEIL;
            buf[ch * F + i] = v;
        }
    std::vector<float> before = buf;
    // In blocks, as the engine calls it.
    for (unsigned int s = 0; s < F; s += 512) {
        // Planar per block: copy out, run, copy back.
        unsigned int n = (F - s < 512) ? F - s : 512;
        std::vector<float> blk(n * C);
        for (unsigned int ch = 0; ch < C; ++ch)
            std::memcpy(&blk[ch * n], &buf[ch * F + s], n * sizeof(float));
        rig.inst->filter(blk.data(), n, n, C, SR, 0.0);
        for (unsigned int ch = 0; ch < C; ++ch)
            std::memcpy(&buf[ch * F + s], &blk[ch * n], n * sizeof(float));
    }
    EXPECT(std::memcmp(buf.data(), before.data(), buf.size() * sizeof(float)) == 0,
           "the brick-walled signal changed");
    EXPECT(rig.inst->gain() == 1.0, "gain %.9f != 1", rig.inst->gain());
}

// The golden impulse: 2.0 at frame 10 on both channels. The gain drops to
// ceiling/2 there and recovers as 1 - (1 - ceiling/2) * r^m.
static void testGoldenImpulse() {
    std::printf("Test: the golden impulse response\n");
    Rig rig;
    constexpr unsigned int F = 9600, C = 2, AT = 10;
    std::vector<float> buf(F * C, 0.0f);
    std::vector<float> ones(F * C, 0.0f);
    buf[0 * F + AT] = 2.0f;
    buf[1 * F + AT] = 2.0f;
    rig.run(buf.data(), F, C);
    EXPECT(buf[AT] == CEIL, "the impulse leaves at %.9f, not the ceiling", buf[AT]);
    for (unsigned int i = 0; i < AT; ++i)
        EXPECT(buf[i] == 0.0f, "frame %u before the impulse changed", i);
    // Probe the gain itself with a second rig fed unit samples after it.
    Rig probe;
    std::vector<float> p(F * C, 0.0f);
    p[0 * F + AT] = 2.0f;
    p[1 * F + AT] = 2.0f;
    for (unsigned int i = AT + 1; i < F; ++i) { p[i] = 0.5f; p[F + i] = -0.5f; }
    probe.run(p.data(), F, C);
    const double r = std::exp(-1000.0 / (80.0 * 48000.0));
    double worst = 0;
    for (unsigned int m = 1; m < F - AT; ++m) {
        const double want = 1.0 - (1.0 - (double)CEIL / 2.0) * std::pow(r, (double)m);
        const double got = p[AT + m] / 0.5;
        const double gotR = p[F + AT + m] / -0.5;
        worst = std::fmax(worst, std::fabs(got - want));
        EXPECT(got == gotR, "frame %u: the channels differ (stereo-linked)", AT + m);
    }
    EXPECT(worst < 1e-7, "the release departs from the golden by %.3g", worst);
    std::printf("    largest departure from the golden: %.3g\n", worst);
    // One time constant (80 ms = 3840 frames): 1/e of the way left to go.
    const double tau = p[AT + 3840] / 0.5;
    const double left = (1.0 - tau) / (1.0 - (double)CEIL / 2.0);
    EXPECT(std::fabs(left - std::exp(-1.0)) < 1e-5, "1/e at tau: %.6f", left);
}

// No sample leaves above the ceiling, far over it and in any block size.
static void testCeilingHeld() {
    std::printf("Test: no sample passes the ceiling\n");
    Rig rig;
    constexpr unsigned int F = 4800, C = 2;
    float peak = 0;
    for (int b = 0; b < 40; ++b) {
        std::vector<float> buf(F * C);
        for (auto& v : buf) v = 4.0f * noise();
        rig.run(buf.data(), F, C);
        for (auto v : buf) peak = std::fmax(peak, std::fabs(v));
    }
    EXPECT(peak <= CEIL, "peak %.9f > ceiling %.9f", peak, CEIL);
    std::printf("    peak %.9f (ceiling %.9f)\n", peak, CEIL);
}

// A snapshot taken mid-release restores the gain exactly.
static void testSnapshot() {
    std::printf("Test: snapshot and restore\n");
    Rig rig;
    constexpr unsigned int F = 256, C = 2;
    std::vector<float> buf(F * C, 0.0f);
    buf[5] = 3.0f;
    rig.run(buf.data(), F, C);
    SoLoud::FilterStateSnapshot* s = rig.inst->captureState();
    const double g = rig.inst->gain();
    EXPECT(g < 1.0, "gain still releasing");
    std::vector<float> a(F * C, 0.3f), b(F * C, 0.3f);
    rig.run(a.data(), F, C);
    rig.inst->restoreState(s);
    EXPECT(rig.inst->gain() == g, "restored gain %.9f != %.9f", rig.inst->gain(), g);
    rig.run(b.data(), F, C);
    EXPECT(std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0,
           "the replay after restore differs");
    delete s;
}

int main() {
    testCeilingLiteral();
    testBrickWalledBitExact();
    testGoldenImpulse();
    testCeilingHeld();
    testSnapshot();
    std::printf("\n%d assertions, %d failures\n", g_assertions, g_failures);
    return g_failures == 0 ? 0 : 1;
}

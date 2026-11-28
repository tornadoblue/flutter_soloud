#include "master_limiter.h"

#include <cmath>

namespace {
struct MasterLimiterState : public SoLoud::FilterStateSnapshot {
  double gain;
};

double releaseCoef(float releaseMs, float samplerate) {
  // The golden's exp(-1000 / (ms * rate)), in double.
  return std::exp(-1000.0 / ((double)releaseMs * (double)samplerate));
}
} // namespace

MasterLimiterInstance::MasterLimiterInstance(MasterLimiter *aParent) {
  mParent = aParent;
  initParams(2);
  mParam[MasterLimiter::CEILING] = aParent->mCeiling;
  mParam[MasterLimiter::RELEASE_TIME] = aParent->mReleaseTime;
  mGain = 1.0;
  mRelease = 0.0;
  mReleaseMs = -1.0f;
  mSamplerate = -1.0f;
}

void MasterLimiterInstance::filter(float *aBuffer, unsigned int aSamples,
                                   unsigned int aBufferSize,
                                   unsigned int aChannels, float aSamplerate,
                                   SoLoud::time aTime) {
  updateParams(aTime);
  const double ceiling = (double)mParam[MasterLimiter::CEILING];
  const float releaseMs = mParam[MasterLimiter::RELEASE_TIME];
  if (releaseMs != mReleaseMs || aSamplerate != mSamplerate) {
    mRelease = releaseCoef(releaseMs, aSamplerate);
    mReleaseMs = releaseMs;
    mSamplerate = aSamplerate;
  }
  const double r = mRelease;
  double g = mGain;
  // SoLoud's buffers are PLANAR: channel ch is [ch * aBufferSize, + aSamples).
  const size_t stride = (size_t)aBufferSize;
  for (unsigned int i = 0; i < aSamples; ++i) {
    float peak = 0.0f;
    for (unsigned int ch = 0; ch < aChannels; ++ch) {
      const float a = std::fabs(aBuffer[i + (size_t)ch * stride]);
      if (a > peak)
        peak = a;
    }
    g = 1.0 - (1.0 - g) * r;
    if ((double)peak > ceiling) {
      const double need = ceiling / (double)peak;
      if (need < g)
        g = need;
    }
    if (g != 1.0) {
      for (unsigned int ch = 0; ch < aChannels; ++ch) {
        float &x = aBuffer[i + (size_t)ch * stride];
        x = (float)((double)x * g);
      }
    }
  }
  mGain = g;
}

SoLoud::FilterStateSnapshot *MasterLimiterInstance::captureState() {
  MasterLimiterState *s = new MasterLimiterState();
  s->gain = mGain;
  return s;
}

void MasterLimiterInstance::restoreState(SoLoud::FilterStateSnapshot *aState) {
  MasterLimiterState *s = static_cast<MasterLimiterState *>(aState);
  if (s != nullptr)
    mGain = s->gain;
}

MasterLimiter::MasterLimiter() {
  mCeiling = MASTER_LIMITER_DEFAULT_CEILING;
  mReleaseTime = MASTER_LIMITER_DEFAULT_RELEASE_MS;
}

int MasterLimiter::getParamCount() { return 2; }

const char *MasterLimiter::getParamName(unsigned int aParamIndex) {
  switch (aParamIndex) {
  case CEILING:
    return "Ceiling";
  case RELEASE_TIME:
    return "Release Time";
  }
  return "Ceiling";
}

unsigned int MasterLimiter::getParamType(unsigned int /*aParamIndex*/) {
  return FLOAT_PARAM;
}

float MasterLimiter::getParamMax(unsigned int aParamIndex) {
  switch (aParamIndex) {
  case CEILING:
    return 1.0f;
  case RELEASE_TIME:
    return 1000.0f;
  }
  return 1.0f;
}

float MasterLimiter::getParamMin(unsigned int aParamIndex) {
  switch (aParamIndex) {
  case CEILING:
    return 0.001f;
  case RELEASE_TIME:
    return 1.0f;
  }
  return 0.0f;
}

SoLoud::FilterInstance *MasterLimiter::createInstance() {
  return new MasterLimiterInstance(this);
}

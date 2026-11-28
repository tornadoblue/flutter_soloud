#ifndef MASTER_LIMITER_H
#define MASTER_LIMITER_H

#include "../soloud/include/soloud.h"
#include "../soloud/include/soloud_filter.h"

// Bandsterr's master safety limiter: ZERO look-ahead (it adds no latency and
// delays nothing), stereo-linked (one gain per frame on every channel).
//
// Per frame: the gain first recovers toward unity by a one-pole release,
//   g = 1 - (1 - g) * r,   r = exp(-1 / (release_s * samplerate)),
// then drops to whatever the frame needs,
//   g = min(g, ceiling / max_ch |x|)   when that peak is over the ceiling.
// So no sample leaves above the ceiling, and a signal that never passes it is
// untouched, bit for bit (the gain stays exactly 1 and no multiply is made).
//
// The golden it is held to is Bandsterr's `MasterLimiter`
// (packages/bandsterr_core/lib/src/master_limiter.dart). The ceiling's
// default is the float32 nearest 10^(-0.1/20), WRITTEN OUT (0.988553107f) and
// held equal across the Dart, C++, Swift and JS implementations: the float
// lies above the double, so a sample stored at the float ceiling is not over.
//
// Unlike SoLoud's `Limiter` (src/filters/limiter.cpp), which always looks
// ahead at least 2 samples, this one can sit on the live master.
class MasterLimiter;

#define MASTER_LIMITER_DEFAULT_CEILING 0.988553107f
#define MASTER_LIMITER_DEFAULT_RELEASE_MS 80.0f

class MasterLimiterInstance : public SoLoud::FilterInstance {
  MasterLimiter *mParent;
  // The gain and its release run in DOUBLE, as the golden does: in float the
  // release drifts (2e-5 from the golden over one time constant) and
  // x * (ceiling / x) can round one ulp over the ceiling. Each sample is
  // (float)((double)x * gain), the golden's own operation.
  double mGain;       // the gain the last frame was given
  double mRelease;    // the one-pole release coefficient per frame
  float mReleaseMs;   // what mRelease was computed from
  float mSamplerate;  // ...and at which rate

public:
  virtual void filter(float *aBuffer, unsigned int aSamples,
                      unsigned int aBufferSize, unsigned int aChannels,
                      float aSamplerate, SoLoud::time aTime);
  virtual SoLoud::FilterStateSnapshot *captureState();
  virtual void restoreState(SoLoud::FilterStateSnapshot *aState);
  MasterLimiterInstance(MasterLimiter *aParent);

  /// The gain the last frame was given (1 when untouched); for tests.
  double gain() const { return mGain; }
};

class MasterLimiter : public SoLoud::Filter {
public:
  enum FILTERATTRIBUTE {
    // The linear ceiling no output sample passes.
    CEILING = 0,
    // The release's time constant, ms.
    RELEASE_TIME = 1
  };
  float mCeiling;
  float mReleaseTime;

  virtual int getParamCount();
  virtual const char *getParamName(unsigned int aParamIndex);
  virtual unsigned int getParamType(unsigned int aParamIndex);
  virtual float getParamMax(unsigned int aParamIndex);
  virtual float getParamMin(unsigned int aParamIndex);
  virtual SoLoud::FilterInstance *createInstance();
  MasterLimiter();
};

#endif // MASTER_LIMITER_H

#ifndef PITCH_SHIFT_FILTER_H
#define PITCH_SHIFT_FILTER_H

#include <cstring>
#include <vector>

#include "../soloud/include/soloud.h"
#include "signalsmith-stretch/signalsmith-stretch.h"

class PitchShift;

class PitchShiftInstance : public SoLoud::FilterInstance {
  signalsmith::stretch::SignalsmithStretch<float> mStretch;
  PitchShift *mParent;
  unsigned int mChannelCount = 0;
  float mSampleRate = 0;

  // Scratch for filter(): sized when the stretcher is configured and only ever
  // GROWN, so the audio thread allocates nothing in steady state (the
  // upstream filter built three std::vectors per 512-sample block).
  std::vector<float *> mInPtrs;
  std::vector<float *> mOutPtrs;
  std::vector<float> mOutBuffer;

  /// (Re)configures the stretcher for [aChannels] at [aSamplerate] and
  /// publishes its latency as the LATENCY parameter.
  void configure(unsigned int aChannels, float aSamplerate);

public:
  virtual void filter(float *aBuffer, unsigned int aSamples,
                      unsigned int aBufferSize, unsigned int aChannels,
                      float aSamplerate, SoLoud::time aTime);
  PitchShiftInstance(PitchShift *aParent);
  void setFilterParameter(unsigned int aAttributeId, float aValue);
};

class PitchShift : public SoLoud::Filter {

public:
  /// LATENCY is READ-ONLY: the stretcher's delay from input to output at a
  /// 1:1 ratio, in SECONDS, (inputLatency() + outputLatency()) / sampleRate.
  /// It is the value the filter really delays the audio by (measured against
  /// a click fixture in StemJam's S0 bench), so a player can place heard time
  /// from it instead of hard-coding a preset's block size.
  enum FILTERATTRIBUTE { WET = 0, SHIFT = 1, SEMITONES = 2, LATENCY = 3 };
  float mWet;
  float mShift;
  float mSemitones;
  /// The format the filter will run in, when the creator knows it (a bus or
  /// the global chain: the engine's rate and channels). With it the stretcher
  /// is configured when the instance is CREATED, off the audio thread, and
  /// LATENCY is readable at once. 0 = unknown: configured on the first block.
  float mHintSamplerate;
  unsigned int mHintChannels;
  virtual int getParamCount();
  virtual const char *getParamName(unsigned int aParamIndex);
  virtual unsigned int getParamType(unsigned int aParamIndex);
  virtual float getParamMax(unsigned int aParamIndex);
  virtual float getParamMin(unsigned int aParamIndex);
  SoLoud::result setParam(unsigned int aParamIndex, float aValue);
  virtual SoLoud::FilterInstance *createInstance();
  PitchShift(float aHintSamplerate = 0, unsigned int aHintChannels = 2);
};

#endif

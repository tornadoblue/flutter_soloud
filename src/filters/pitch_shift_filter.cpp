#include "pitch_shift_filter.h"

#include <cmath>
#include <vector>

PitchShiftInstance::PitchShiftInstance(PitchShift *aParent) {
  mParent = aParent;
  initParams(4);
  mParam[PitchShift::WET] = aParent->mWet;
  mParam[PitchShift::SHIFT] = aParent->mShift;
  mParam[PitchShift::SEMITONES] = aParent->mSemitones;
  mParam[PitchShift::LATENCY] = 0.0f;
  // Configure NOW when the creator told us the format: the first audio block
  // then finds a ready stretcher, and the latency is readable at once.
  if (aParent->mHintSamplerate > 0 && aParent->mHintChannels > 0) {
    configure(aParent->mHintChannels, aParent->mHintSamplerate);
  }
}

void PitchShiftInstance::configure(unsigned int aChannels, float aSamplerate) {
  mChannelCount = aChannels;
  mSampleRate = aSamplerate;
  mStretch.presetDefault(static_cast<int>(aChannels), aSamplerate);
  mInPtrs.assign(aChannels, nullptr);
  mOutPtrs.assign(aChannels, nullptr);
  // One SoLoud block per channel; grown in filter() if a caller ever hands a
  // larger one. SAMPLE_GRANULARITY is the block every voice filter sees.
  mOutBuffer.resize(static_cast<size_t>(aChannels) * SAMPLE_GRANULARITY);
  mParam[PitchShift::LATENCY] =
      static_cast<float>(mStretch.inputLatency() + mStretch.outputLatency()) /
      aSamplerate;
}

void PitchShiftInstance::filter(float *aBuffer, unsigned int aSamples,
                                unsigned int aBufferSize,
                                unsigned int aChannels, float aSamplerate,
                                SoLoud::time aTime) {
  updateParams(aTime);
  if (aSamples == 0 || aChannels == 0)
    return;

  // Reconfigure the stretcher if the format is not the one it was made for.
  if (mChannelCount != aChannels || mSampleRate != aSamplerate) {
    configure(aChannels, aSamplerate);
  }

  // Set the pitch shift factor
  mStretch.setTransposeFactor(mParam[PitchShift::SHIFT]);

  const float dryRatio = 1.0f - mParam[PitchShift::WET];
  const float wetRatio = mParam[PitchShift::WET];

  // Grow-only: a no-op in steady state.
  const size_t needed = static_cast<size_t>(aSamples) * aChannels;
  if (mOutBuffer.size() < needed)
    mOutBuffer.resize(needed);

  // SignalSmith expects channel-separated buffers (float**). SoLoud hands the
  // channels planar with a stride of aBufferSize (not aSamples: they differ in
  // a global filter's last partial block). One stretcher for all channels
  // keeps the stereo image, which a per-channel filterChannels() would not.
  for (unsigned int ch = 0; ch < aChannels; ch++) {
    mInPtrs[ch] = aBuffer + static_cast<size_t>(ch) * aBufferSize;
    mOutPtrs[ch] = mOutBuffer.data() + static_cast<size_t>(ch) * aSamples;
  }

  // Process all channels together
  mStretch.process(mInPtrs.data(), static_cast<int>(aSamples), mOutPtrs.data(),
                   static_cast<int>(aSamples));

  // Apply wet/dry mix and copy back to buffer. (wet < 1 blends an UN-DELAYED
  // dry with the delayed wet, a comb filter: only wet == 1 is meaningful.)
  for (unsigned int ch = 0; ch < aChannels; ch++) {
    float *channelIn = mInPtrs[ch];
    float *channelOut = mOutPtrs[ch];

    if (wetRatio < 1.0f) {
      for (unsigned int j = 0; j < aSamples; j++) {
        channelIn[j] = channelIn[j] * dryRatio + channelOut[j] * wetRatio;
      }
    } else {
      std::memcpy(channelIn, channelOut, aSamples * sizeof(float));
    }
  }
}

void PitchShiftInstance::setFilterParameter(unsigned int aAttributeId,
                                            float aValue) {
  if (aAttributeId >= mNumParams)
    return;

  mParamFader[aAttributeId].mActive = 0;

  switch (aAttributeId) {
  case PitchShift::WET:
    if (aValue < 0.f || aValue > 1.f)
      break;
    mParam[PitchShift::WET] = aValue;
    break;
  case PitchShift::SHIFT:
    if (aValue < mParent->getParamMin(PitchShift::SHIFT) ||
        aValue > mParent->getParamMax(PitchShift::SHIFT))
      return;
    mParam[PitchShift::SHIFT] = aValue;
    mParam[PitchShift::SEMITONES] = 12 * log2f(aValue);
    break;
  case PitchShift::SEMITONES:
    if (aValue < mParent->getParamMin(PitchShift::SEMITONES) ||
        aValue > mParent->getParamMax(PitchShift::SEMITONES))
      return;
    mParam[PitchShift::SEMITONES] = aValue;
    mParam[PitchShift::SHIFT] = pow(2., aValue / 12.);
    break;
  case PitchShift::LATENCY:
    return; // read-only: the stretcher's own report
  }

  mParamChanged |= 1 << aAttributeId;
}

SoLoud::result PitchShift::setParam(unsigned int aParamIndex, float aValue) {
  switch (aParamIndex) {
  case WET:
    if (aValue < 0.f || aValue > 1.f)
      break;
    mWet = aValue;
    break;
  case SHIFT:
    if (aValue < getParamMin(SHIFT) || aValue > getParamMax(SHIFT))
      return SoLoud::INVALID_PARAMETER;
    mShift = aValue;
    mSemitones = 12 * log2f(mShift);
    break;
  case SEMITONES:
    if (aValue < getParamMin(SEMITONES) || aValue > getParamMax(SEMITONES))
      return SoLoud::INVALID_PARAMETER;
    mSemitones = aValue;
    mShift = pow(2., mSemitones / 12.);
    break;
  case LATENCY:
    return SoLoud::INVALID_PARAMETER; // read-only
  }
  return SoLoud::SO_NO_ERROR;
}

int PitchShift::getParamCount() { return 4; }

const char *PitchShift::getParamName(unsigned int aParamIndex) {
  switch (aParamIndex) {
  case WET:
    return "Wet";
  case SHIFT:
    return "Shift";
  case SEMITONES:
    return "Semitones";
  case LATENCY:
    return "Latency";
  }
  return "Wet";
}

unsigned int PitchShift::getParamType(unsigned int aParamIndex) {
  return FLOAT_PARAM;
}

float PitchShift::getParamMax(unsigned int aParamIndex) {
  switch (aParamIndex) {
  case WET:
    return 1.f;
  case SHIFT:
    return 3.f;
  case SEMITONES:
    return 36.f;
  case LATENCY:
    return 1.f; // seconds
  }
  return 1;
}

float PitchShift::getParamMin(unsigned int aParamIndex) {
  switch (aParamIndex) {
  case WET:
    return 0.f;
  case SHIFT:
    return 0.1f;
  case SEMITONES:
    return -36.f;
  case LATENCY:
    return 0.f;
  }
  return 1;
}

PitchShift::PitchShift(float aHintSamplerate, unsigned int aHintChannels) {
  mWet = 1.0f;
  mShift = 1.0f;
  mSemitones = 0.0f;
  mHintSamplerate = aHintSamplerate;
  mHintChannels = aHintChannels;
}

SoLoud::FilterInstance *PitchShift::createInstance() {
  return new PitchShiftInstance(this);
}

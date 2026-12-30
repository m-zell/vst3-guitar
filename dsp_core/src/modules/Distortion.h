#pragma once

#include "gtr/core/IAudioModule.h"
#include "gtr/dsp/Filters.h"
#include "gtr/dsp/Oversampler.h"
#include "gtr/dsp/Smoothing.h"

namespace gtr
{

/** Two clipping stages, soft and hard, between a tightening low cut and a three-band EQ. */
class Distortion final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo();
    explicit Distortion(const ModuleContext&);

    void prepare(double sampleRate, int maxBlockSize) override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;
    [[nodiscard]] int latencySamples() const noexcept override { return Oversampler::kLatency; }

private:
    ParameterRef<float> gain, tight, low, mid, high, level;
    ParameterRef<int> oversampling;

    double sampleRate = 48000;
    Oversampler oversampler;
    Biquad lowCut, lowShelf, midPeak, highShelf;
    OnePole softInput, softOutput, hardInput, hardOutput; // inside of the oversampled stage
    BlockSmoother tightValue, lowValue, midValue, highValue;
    LinearRamp drive, output;
};

} // namespace gtr

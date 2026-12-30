#pragma once

#include "gtr/core/IAudioModule.h"
#include "gtr/dsp/Filters.h"
#include "gtr/dsp/Oversampler.h"
#include "gtr/dsp/Smoothing.h"

namespace gtr
{

/** Soft-clipping overdrive in the style of an op-amp with diodes in its feedback loop. */
class Overdrive final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo();
    explicit Overdrive(const ModuleContext&);

    void prepare(double sampleRate, int maxBlockSize) override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;
    [[nodiscard]] int latencySamples() const noexcept override { return Oversampler::kLatency; }

private:
    ParameterRef<float> drive, tone, level;
    ParameterRef<int> oversampling;

    double sampleRate = 48000;
    Oversampler oversampler;
    OnePole bassSplit, feedbackCapacitor; // inside of the oversampled stage
    OnePole toneFilter;
    Biquad presence;
    BlockSmoother toneValue;
    LinearRamp gain, output;
};

} // namespace gtr

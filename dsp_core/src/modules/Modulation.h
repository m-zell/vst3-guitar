#pragma once

#include "gtr/core/IAudioModule.h"
#include "gtr/dsp/DelayLine.h"
#include "gtr/dsp/Filters.h"
#include "gtr/dsp/Smoothing.h"

namespace gtr
{

/** Sine LFO with a quarter period between left and right. */
class StereoLfo
{
public:
    void prepare(double newSampleRate) noexcept { sampleRate = newSampleRate; }
    void reset() noexcept { phase = 0; }
    void setRate(float hertz) noexcept { increment = hertz / sampleRate; }

    void advance() noexcept
    {
        phase += increment;
        phase -= std::floor(phase);
    }

    /** Between -1 and 1. */
    [[nodiscard]] float value(int channel) const noexcept { return float(std::sin(2.0 * kPi * (phase + 0.25 * channel))); }

private:
    double sampleRate = 48000, phase = 0, increment = 0;
};

/** One delay line per side, slowly detuned against the dry signal. */
class Chorus final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo();
    explicit Chorus(const ModuleContext&);

    void prepare(double sampleRate, int maxBlockSize) override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;

private:
    ParameterRef<float> rate, depth, mix;

    double sampleRate = 48000;
    StereoLfo lfo;
    DelayLine delay;
    OnePole darkening;
    LinearRamp depthRamp, mixRamp;
};

/** Short modulated delay with feedback of either sign. */
class Flanger final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo();
    explicit Flanger(const ModuleContext&);

    void prepare(double sampleRate, int maxBlockSize) override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;

private:
    ParameterRef<float> rate, depth, feedback, mix;

    double sampleRate = 48000;
    StereoLfo lfo;
    DelayLine delay;
    LinearRamp depthRamp, feedbackRamp, mixRamp;
};

} // namespace gtr

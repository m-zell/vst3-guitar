#pragma once

#include "gtr/core/AudioBuffer.h"
#include "gtr/dsp/Math.h"

#include <array>

namespace gtr
{

/** Second order section after the Audio EQ Cookbook by Robert Bristow-Johnson. */
struct BiquadCoefficients
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

    static BiquadCoefficients lowPass(double sampleRate, double frequency, double q = 0.7071) noexcept;
    static BiquadCoefficients highPass(double sampleRate, double frequency, double q = 0.7071) noexcept;
    static BiquadCoefficients peak(double sampleRate, double frequency, double q, double gainDb) noexcept;
    static BiquadCoefficients lowShelf(double sampleRate, double frequency, double gainDb) noexcept;
    static BiquadCoefficients highShelf(double sampleRate, double frequency, double gainDb) noexcept;
};

/** Stereo biquad in transposed direct form II. Double precision keeps low cutoffs stable when oversampled. */
class Biquad
{
public:
    void set(const BiquadCoefficients& coefficients) noexcept { c = coefficients; }
    void reset() noexcept { state = {}; }

    float process(int channel, float input) noexcept
    {
        auto& s = state[size_t(channel)];
        const double x = input;
        const auto y = c.b0 * x + s[0];
        s[0] = c.b1 * x - c.a1 * y + s[1];
        s[1] = c.b2 * x - c.a2 * y;
        return float(y);
    }

    void process(AudioBuffer& buffer) noexcept
    {
        for (int channel = 0; channel < kNumChannels; ++channel)
        {
            auto* data = buffer.channel(channel);
            for (int i = 0; i < buffer.numFrames(); ++i)
                data[i] = process(channel, data[i]);
        }
    }

private:
    BiquadCoefficients c;
    std::array<std::array<double, 2>, kNumChannels> state{};
};

/** Stereo RC filter. lowPass() and highPass() share the state, so use only one of them per instance. */
class OnePole
{
public:
    void setCutoff(double sampleRate, double frequency) noexcept
    {
        coefficient = float(1.0 - std::exp(-2.0 * kPi * std::min(frequency / sampleRate, 0.49)));
    }
    void reset() noexcept { state = {}; }

    float lowPass(int channel, float input) noexcept
    {
        auto& s = state[size_t(channel)];
        s += coefficient * (input - s);
        return s;
    }
    float highPass(int channel, float input) noexcept { return input - lowPass(channel, input); }

private:
    float coefficient = 1.0f;
    std::array<float, kNumChannels> state{};
};

} // namespace gtr

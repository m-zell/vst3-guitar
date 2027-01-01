#pragma once

#include "gtr/dsp/Filters.h"
#include "gtr/dsp/Math.h"

namespace gtr
{

/**
    One triode gain stage: gain, asymmetric saturation, coupling capacitor and Miller capacitance.

    The grid conducts on positive half-waves and squeezes them earlier than the negative ones. This produces the even
    harmonics of a tube. A higher bias shifts more signal into the squeezed half, as in a "cold clipper" stage.
*/
class TubeStage
{
public:
    /** The character of a stage. */
    struct Settings
    {
        float gain = 1.0f;        ///< Gain in front of the saturation.
        float bias = 0.0f;        ///< Shift of the working point. Higher values are less symmetric.
        double lowCut = 20.0;     ///< Coupling capacitor behind the stage, in hertz.
        double highCut = 15000.0; ///< Miller capacitance in front of the stage, in hertz.
    };

    /** Changes the whole stage.
        @param sampleRate In hertz.
        @param settings   The new character. */
    void set(double sampleRate, const Settings& settings) noexcept
    {
        gain = settings.gain;
        bias = settings.bias;
        input.setCutoff(sampleRate, settings.highCut);
        output.setCutoff(sampleRate, settings.lowCut);
        rest = shape(bias);
    }

    /** Changes only the gain, cheap enough for every sample.
        @param newGain See Settings::gain. */
    void setGain(float newGain) noexcept { gain = newGain; }

    /** Forgets all past audio. */
    void reset() noexcept
    {
        input.reset();
        output.reset();
    }

    /** Amplifies one sample. A triode inverts the signal.
        @param channel 0 is left, 1 is right.
        @param x       The sample.
        @return The amplified sample. */
    float process(int channel, float x) noexcept
    {
        const auto driven = gain * input.lowPass(channel, x) + bias;
        return -output.highPass(channel, shape(driven) - rest); // a triode inverts
    }

private:
    static float shape(float x) noexcept { return x > 0 ? softClip(x) : softClip(x * 0.65f) * (1.0f / 0.65f); }

    float gain = 1.0f, bias = 0.0f, rest = 0.0f;
    OnePole input, output;
};

/** Push-pull power stage: symmetric saturation with a supply voltage that sags under load. */
class PowerStage
{
public:
    /** Changes the power supply.
        @param sampleRate In hertz.
        @param sagAmount  How far the supply gives way under full load, from 0 (stiff) to below 1. */
    void set(double sampleRate, float sagAmount) noexcept
    {
        sag = sagAmount;
        attack = float(1.0 - std::exp(-1.0 / (0.008 * sampleRate)));
        release = float(1.0 - std::exp(-1.0 / (0.12 * sampleRate)));
    }

    /** The supply recovers at once. */
    void reset() noexcept { load = {}; }

    /** Amplifies one sample.
        @param channel 0 is left, 1 is right.
        @param x       The sample.
        @return The saturated sample. */
    float process(int channel, float x) noexcept
    {
        auto& current = load[size_t(channel)];
        const auto supply = 1.0f - sag * current;
        const auto y = supply * softClip(x / supply);
        const auto level = std::abs(y);
        current += (level > current ? attack : release) * (level - current);
        return y;
    }

private:
    float sag = 0.0f, attack = 1.0f, release = 1.0f;
    std::array<float, kNumChannels> load{};
};

} // namespace gtr

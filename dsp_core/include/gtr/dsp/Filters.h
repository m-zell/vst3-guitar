#pragma once

#include "gtr/core/AudioBuffer.h"
#include "gtr/dsp/Math.h"

#include <array>
#include <cstddef>

namespace gtr
{

/** Second order section after the Audio EQ Cookbook by Robert Bristow-Johnson. */
struct BiquadCoefficients
{
    double b0 = 1; ///< Weight of the input.
    double b1 = 0; ///< Weight of the input one sample ago.
    double b2 = 0; ///< Weight of the input two samples ago.
    double a1 = 0; ///< Weight of the output one sample ago, which is subtracted.
    double a2 = 0; ///< Weight of the output two samples ago, which is subtracted.

    /** Removes everything above a frequency, with 12 dB per octave.
        @param sampleRate In hertz.
        @param frequency  Corner in hertz.
        @param q          Height of the corner. The default is flat.
        @return The coefficients for Biquad::set(). */
    static BiquadCoefficients lowPass(double sampleRate, double frequency, double q = 0.7071) noexcept;
    /** Removes everything below a frequency, with 12 dB per octave.
        @param sampleRate In hertz.
        @param frequency  Corner in hertz.
        @param q          Height of the corner. The default is flat.
        @return The coefficients for Biquad::set(). */
    static BiquadCoefficients highPass(double sampleRate, double frequency, double q = 0.7071) noexcept;
    /** Raises or lowers the surroundings of a frequency.
        @param sampleRate In hertz.
        @param frequency  Centre in hertz.
        @param q          A higher value makes the bell narrower.
        @param gainDb     Change at the centre in decibels.
        @return The coefficients for Biquad::set(). */
    static BiquadCoefficients peak(double sampleRate, double frequency, double q, double gainDb) noexcept;
    /** Raises or lowers everything below a frequency.
        @param sampleRate In hertz.
        @param frequency  Middle of the slope in hertz.
        @param gainDb     Change of the low end in decibels.
        @return The coefficients for Biquad::set(). */
    static BiquadCoefficients lowShelf(double sampleRate, double frequency, double gainDb) noexcept;
    /** Raises or lowers everything above a frequency.
        @param sampleRate In hertz.
        @param frequency  Middle of the slope in hertz.
        @param gainDb     Change of the high end in decibels.
        @return The coefficients for Biquad::set(). */
    static BiquadCoefficients highShelf(double sampleRate, double frequency, double gainDb) noexcept;
};

/** Filter coefficients that move in a straight line to new values. A control that redesigns its filter once per block would
    otherwise be audible as a row of small clicks.
    Every channel moves on its own, so the channels may be processed one after the other or interleaved.
    @tparam Size Number of coefficients. */
template <size_t Size>
class GlidingCoefficients
{
public:
    using Values = std::array<double, Size>; ///< One set of coefficients.

    /** Starts without a movement.
        @param initial Valid until the first set(). */
    explicit GlidingCoefficients(const Values& initial) noexcept
    {
        for (auto& voice : voices)
            voice.current = voice.target = initial;
    }

    /** The next set() applies at once, because there is no sound yet that could click. */
    void restart() noexcept { fresh = true; }

    /** Starts to move to new values.
        @param values Reached after 256 samples. */
    void set(const Values& values) noexcept
    {
        for (auto& voice : voices)
        {
            voice.target = values;
            voice.remaining = fresh ? 0 : kLength;
            if (fresh)
                voice.current = values;
            else
                for (size_t i = 0; i < Size; ++i)
                    voice.step[i] = (values[i] - voice.current[i]) / kLength;
        }
        fresh = false;
    }

    /** The values for the next sample of a channel.
        @param channel 0 is left, 1 is right.
        @return Valid until the next call. */
    const Values& next(int channel) noexcept
    {
        auto& voice = voices[size_t(channel)];
        if (voice.remaining > 0)
        {
            if (--voice.remaining == 0)
                voice.current = voice.target;
            else
                for (size_t i = 0; i < Size; ++i)
                    voice.current[i] += voice.step[i];
        }
        return voice.current;
    }

private:
    static constexpr int kLength = 256; ///< Longer than a block at 1x, so that a moving control never pauses.

    struct Voice
    {
        Values current{}, target{}, step{};
        int remaining = 0;
    };
    std::array<Voice, kNumChannels> voices;
    bool fresh = true;
};

/** Stereo biquad in transposed direct form II. Double precision keeps low cutoffs stable when oversampled. */
class Biquad
{
public:
    /** Changes the filter. The first call after reset() applies at once, later ones glide.
        @param c For example from BiquadCoefficients::peak(). */
    void set(const BiquadCoefficients& c) noexcept { coefficients.set({c.b0, c.b1, c.b2, c.a1, c.a2}); }
    /** Forgets all past audio. */
    void reset() noexcept
    {
        state = {};
        coefficients.restart();
    }

    /** Filters one sample.
        @param channel 0 is left, 1 is right.
        @param input   The sample.
        @return The filtered sample. */
    float process(int channel, float input) noexcept
    {
        const auto& [b0, b1, b2, a1, a2] = coefficients.next(channel);
        auto& s = state[size_t(channel)];
        const double x = input;
        const auto y = b0 * x + s[0];
        s[0] = b1 * x - a1 * y + s[1];
        s[1] = b2 * x - a2 * y;
        return float(y);
    }

    /** Filters one block.
        @param buffer Changes in place. */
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
    GlidingCoefficients<5> coefficients{{1, 0, 0, 0, 0}};
    std::array<std::array<double, 2>, kNumChannels> state{};
};

/** Stereo RC filter. lowPass() and highPass() share the state, so use only one of them per instance. */
class OnePole
{
public:
    /** Changes the filter.
        @param sampleRate In hertz.
        @param frequency  Corner in hertz. */
    void setCutoff(double sampleRate, double frequency) noexcept
    {
        coefficient = float(1.0 - std::exp(-2.0 * kPi * std::min(frequency / sampleRate, 0.49)));
    }
    /** Forgets all past audio. */
    void reset() noexcept { state = {}; }

    /** Removes high frequencies with 6 dB per octave.
        @param channel 0 is left, 1 is right.
        @param input   The sample.
        @return The filtered sample. */
    float lowPass(int channel, float input) noexcept
    {
        auto& s = state[size_t(channel)];
        s += coefficient * (input - s);
        return s;
    }
    /** Removes low frequencies with 6 dB per octave.
        @param channel 0 is left, 1 is right.
        @param input   The sample.
        @return The filtered sample. */
    float highPass(int channel, float input) noexcept { return input - lowPass(channel, input); }

private:
    float coefficient = 1.0f;
    std::array<float, kNumChannels> state{};
};

} // namespace gtr

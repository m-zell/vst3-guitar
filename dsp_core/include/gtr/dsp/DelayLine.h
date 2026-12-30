#pragma once

#include "gtr/core/AudioBuffer.h"

#include <array>
#include <vector>

namespace gtr
{

/** Stereo ring buffer with fractional reads. prepare() allocates, everything else is safe on the audio thread. */
class DelayLine
{
public:
    void prepare(int maxDelay)
    {
        size_t length = 8;
        while (length < size_t(maxDelay) + 4)
            length *= 2;
        mask = length - 1;
        for (auto& channel : data)
            channel.assign(length, 0.0f);
        writeIndex = 0;
    }

    void reset() noexcept
    {
        for (auto& channel : data)
            std::fill(channel.begin(), channel.end(), 0.0f);
    }

    void write(int channel, float value) noexcept { data[size_t(channel)][writeIndex & mask] = value; }

    /** Moves on by one sample, after both channels have been written and read. */
    void advance() noexcept { ++writeIndex; }

    /** A delay of 0 is the value written last. */
    [[nodiscard]] float read(int channel, int delay) const noexcept
    {
        return data[size_t(channel)][(writeIndex - size_t(delay)) & mask];
    }

    /** Cubic Hermite interpolation. The delay must be at least 1 sample. */
    [[nodiscard]] float read(int channel, float delay) const noexcept
    {
        const auto whole = int(delay);
        const auto t = delay - float(whole);
        const auto a = read(channel, whole - 1), b = read(channel, whole), c = read(channel, whole + 1),
                   d = read(channel, whole + 2);
        const auto slope0 = 0.5f * (c - a), slope1 = 0.5f * (d - b);
        const auto difference = b - c;
        return b + t * (slope0 + t * (-3.0f * difference - 2.0f * slope0 - slope1 + t * (2.0f * difference + slope0 + slope1)));
    }

private:
    std::array<std::vector<float>, kNumChannels> data;
    size_t writeIndex = 0, mask = 0;
};

/** Delays a stereo signal by a whole number of samples that is fixed in prepare(). */
class FixedDelay
{
public:
    void prepare(int delayInSamples)
    {
        delay = delayInSamples;
        if (delay > 0)
            line.prepare(delay);
    }

    void reset() noexcept { line.reset(); }
    [[nodiscard]] int samples() const noexcept { return delay; }

    /** Input and output may be the same buffer. */
    void process(const AudioBuffer& input, const AudioBuffer& output) noexcept
    {
        if (delay == 0)
            return output.copyFrom(input);
        for (int i = 0; i < input.numFrames(); ++i)
        {
            for (int channel = 0; channel < kNumChannels; ++channel)
            {
                line.write(channel, input.channel(channel)[i]);
                output.channel(channel)[i] = line.read(channel, delay);
            }
            line.advance();
        }
    }

private:
    DelayLine line;
    int delay = 0;
};

} // namespace gtr

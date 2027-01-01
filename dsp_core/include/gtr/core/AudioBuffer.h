#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <vector>

namespace gtr
{

/** Every bus inside the engine is stereo. Mono sources arrive with both channels carrying the same signal. */
inline constexpr int kNumChannels = 2;

/** A non-owning view of planar stereo audio. Copying it is cheap and never allocates. */
class AudioBuffer
{
public:
    AudioBuffer() = default;
    /** Refers to existing memory.
        @param left      First sample of the left channel.
        @param right     First sample of the right channel.
        @param numFrames Length of both channels. */
    AudioBuffer(float* left, float* right, int numFrames) noexcept : channels{left, right}, frames(numFrames) {}

    /** The length of each channel.
        @return Number of samples per channel. */
    [[nodiscard]] int numFrames() const noexcept { return frames; }

    /** Access to the samples. Possible on a const view as well, because the view does not own them.
        @param index 0 is left, 1 is right.
        @return First sample of the channel. */
    [[nodiscard]] float* channel(int index) const noexcept
    {
        assert(index >= 0 && index < kNumChannels);
        return channels[size_t(index)];
    }

    /** A view of a part of this buffer.
        @param start     First frame of the part.
        @param numFrames Length of the part. It must lie within this buffer.
        @return Refers to the same memory. */
    [[nodiscard]] AudioBuffer slice(int start, int numFrames) const noexcept
    {
        assert(start >= 0 && start + numFrames <= frames);
        return {channels[0] + start, channels[1] + start, numFrames};
    }

    /** Fills both channels with silence. */
    void clear() const noexcept
    {
        for (auto* data : channels)
            std::fill_n(data, frames, 0.0f);
    }

    /** Replaces the samples.
        @param source Must have the same length. May be this buffer. */
    void copyFrom(const AudioBuffer& source) const noexcept
    {
        assert(source.frames == frames);
        for (size_t c = 0; c < channels.size(); ++c)
            if (channels[c] != source.channels[c])
                std::copy_n(source.channels[c], frames, channels[c]);
    }

    /** Adds the samples of another buffer.
        @param source Must have the same length. */
    void addFrom(const AudioBuffer& source) const noexcept
    {
        assert(source.frames == frames);
        for (size_t c = 0; c < channels.size(); ++c)
            for (int i = 0; i < frames; ++i)
                channels[c][i] += source.channels[c][i];
    }

private:
    std::array<float*, kNumChannels> channels{};
    int frames = 0;
};

/** Owns the memory behind an AudioBuffer. resize() allocates and must not be called on the audio thread. */
class AudioBufferStorage
{
public:
    AudioBufferStorage() = default;
    /** Allocates at once.
        @param maxFrames See resize(). */
    explicit AudioBufferStorage(int maxFrames) { resize(maxFrames); }

    /** Allocates silent memory. The old content is lost and existing views become invalid.
        @param maxFrames The longest view that will be needed. */
    void resize(int maxFrames)
    {
        capacity = maxFrames;
        data.assign(size_t(maxFrames) * kNumChannels, 0.0f);
    }

    /** The start of the memory as a buffer. Safe on the audio thread.
        @param numFrames At most the size given to resize().
        @return Valid until the next resize(). */
    [[nodiscard]] AudioBuffer view(int numFrames) noexcept
    {
        assert(numFrames <= capacity);
        return {data.data(), data.data() + capacity, numFrames};
    }

private:
    std::vector<float> data;
    int capacity = 0;
};

} // namespace gtr

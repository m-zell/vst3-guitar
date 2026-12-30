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
    AudioBuffer(float* left, float* right, int numFrames) noexcept : channels{left, right}, frames(numFrames) {}

    [[nodiscard]] int numFrames() const noexcept { return frames; }

    [[nodiscard]] float* channel(int index) const noexcept
    {
        assert(index >= 0 && index < kNumChannels);
        return channels[size_t(index)];
    }

    /** A view of a part of this buffer. */
    [[nodiscard]] AudioBuffer slice(int start, int numFrames) const noexcept
    {
        assert(start >= 0 && start + numFrames <= frames);
        return {channels[0] + start, channels[1] + start, numFrames};
    }

    void clear() const noexcept
    {
        for (auto* data : channels)
            std::fill_n(data, frames, 0.0f);
    }

    void copyFrom(const AudioBuffer& source) const noexcept
    {
        assert(source.frames == frames);
        for (size_t c = 0; c < channels.size(); ++c)
            if (channels[c] != source.channels[c])
                std::copy_n(source.channels[c], frames, channels[c]);
    }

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
    explicit AudioBufferStorage(int maxFrames) { resize(maxFrames); }

    void resize(int maxFrames)
    {
        capacity = maxFrames;
        data.assign(size_t(maxFrames) * kNumChannels, 0.0f);
    }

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

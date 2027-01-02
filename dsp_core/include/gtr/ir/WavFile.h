#pragma once

#include "gtr/core/Status.h"

#include <string>
#include <vector>

namespace gtr
{

/** Samples with their sample rate. */
struct WavData
{
    double sampleRate = 0;                    ///< In hertz.
    std::vector<std::vector<float>> channels; ///< All of the same length.

    /** The length of the file.
        @return Samples per channel. */
    [[nodiscard]] size_t numFrames() const noexcept { return channels.empty() ? 0 : channels[0].size(); }
};

/** Reads PCM (8, 16, 24, 32 bit) and float (32, 64 bit) files.
    @param path      UTF-8 on every system.
    @param result    Receives the samples.
    @param maxFrames Longer files are cut off here.
    @return A failure if the file cannot be read. */
Status readWavFile(const std::string& path, WavData& result, size_t maxFrames = 10'000'000);

/** Writes a 32 bit float file.
    @param path UTF-8 on every system.
    @param data The samples.
    @return A failure if the file cannot be written. */
Status writeWavFile(const std::string& path, const WavData& data);

} // namespace gtr

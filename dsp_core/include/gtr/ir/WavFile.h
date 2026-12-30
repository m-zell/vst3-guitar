#pragma once

#include "gtr/core/Status.h"

#include <string>
#include <vector>

namespace gtr
{

struct WavData
{
    double sampleRate = 0;
    std::vector<std::vector<float>> channels;

    [[nodiscard]] size_t numFrames() const noexcept { return channels.empty() ? 0 : channels[0].size(); }
};

/** Reads PCM (8, 16, 24, 32 bit) and float (32, 64 bit) files. The path is UTF-8 on every system. */
Status readWavFile(const std::string& path, WavData& result, size_t maxFrames = 10'000'000);

/** Writes a 32 bit float file. */
Status writeWavFile(const std::string& path, const WavData& data);

} // namespace gtr

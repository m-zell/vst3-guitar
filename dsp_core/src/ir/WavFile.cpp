#include "gtr/ir/WavFile.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace gtr
{

static_assert(std::endian::native == std::endian::little, "WAV files are little-endian");

namespace
{

std::filesystem::path pathFromUtf8(const std::string& text)
{
    return {std::u8string(text.begin(), text.end())};
}

template <typename Value>
Value readAs(const unsigned char* bytes) noexcept
{
    Value value;
    std::memcpy(&value, bytes, sizeof value);
    return value;
}

template <typename Value>
void append(std::vector<char>& bytes, Value value)
{
    const auto* raw = reinterpret_cast<const char*>(&value);
    bytes.insert(bytes.end(), raw, raw + sizeof value);
}

constexpr int kPcm = 1, kFloat = 3, kExtensible = 0xFFFE;

float decodeSample(const unsigned char* p, int format, int bits) noexcept
{
    if (format == kFloat)
        return bits == 64 ? float(readAs<double>(p)) : readAs<float>(p);
    switch (bits)
    {
        case 8: return (float(p[0]) - 128.0f) / 128.0f;
        case 16: return float(readAs<int16_t>(p)) / 32768.0f;
        case 24: return float(int32_t(uint32_t(p[0]) << 8 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 24)) / 2147483648.0f;
        default: return float(readAs<int32_t>(p)) / 2147483648.0f;
    }
}

} // namespace

Status readWavFile(const std::string& path, WavData& result, size_t maxFrames)
{
    std::ifstream file(pathFromUtf8(path), std::ios::binary);
    if (!file)
        return Status::failure("Cannot open \"" + path + "\"");

    unsigned char header[12];
    if (!file.read(reinterpret_cast<char*>(header), sizeof header) || std::memcmp(header, "RIFF", 4) != 0 ||
        std::memcmp(header + 8, "WAVE", 4) != 0)
        return Status::failure("\"" + path + "\" is not a WAV file");

    int format = 0, bits = 0;
    size_t numChannels = 0;
    double sampleRate = 0;
    unsigned char chunk[8];
    while (file.read(reinterpret_cast<char*>(chunk), sizeof chunk))
    {
        const auto size = readAs<uint32_t>(chunk + 4);
        if (std::memcmp(chunk, "fmt ", 4) == 0)
        {
            unsigned char fields[40] = {};
            const auto used = std::min<uint32_t>(size, sizeof fields);
            if (size < 16 || !file.read(reinterpret_cast<char*>(fields), used))
                break;
            format = readAs<uint16_t>(fields);
            numChannels = readAs<uint16_t>(fields + 2);
            sampleRate = readAs<uint32_t>(fields + 4);
            bits = readAs<uint16_t>(fields + 14);
            if (format == kExtensible && size >= 26)
                format = readAs<uint16_t>(fields + 24);
            file.seekg(std::streamoff(size - used + size % 2), std::ios::cur);
        }
        else if (std::memcmp(chunk, "data", 4) == 0)
        {
            const auto supported = (format == kPcm && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) ||
                                   (format == kFloat && (bits == 32 || bits == 64));
            if (!supported || numChannels < 1 || numChannels > 64 || sampleRate < 1000 || sampleRate > 1e6)
                return Status::failure("\"" + path + "\" uses an unsupported WAV format");

            const auto frameBytes = numChannels * size_t(bits / 8);
            const auto wantedFrames = std::min(size_t(size) / frameBytes, maxFrames);

            // Grows with the data that is really there, so a wrong size in the header cannot exhaust the memory
            result.sampleRate = sampleRate;
            result.channels.assign(numChannels, {});
            constexpr size_t framesPerRead = 4096;
            std::vector<unsigned char> bytes(framesPerRead * frameBytes);
            for (size_t done = 0; done < wantedFrames;)
            {
                file.read(reinterpret_cast<char*>(bytes.data()),
                          std::streamsize(std::min(framesPerRead, wantedFrames - done) * frameBytes));
                const auto frames = size_t(file.gcount()) / frameBytes;
                if (frames == 0)
                    break;
                for (size_t i = 0; i < frames; ++i)
                    for (size_t c = 0; c < numChannels; ++c)
                    {
                        const auto sample = decodeSample(bytes.data() + i * frameBytes + c * size_t(bits / 8), format, bits);
                        result.channels[c].push_back(std::isfinite(sample) ? sample : 0.0f);
                    }
                done += frames;
            }
            if (result.numFrames() == 0)
                return Status::failure("\"" + path + "\" contains no audio");
            return Status::success();
        }
        else
            file.seekg(std::streamoff(size) + size % 2, std::ios::cur);
    }
    return Status::failure("\"" + path + "\" is damaged or contains no audio");
}

Status writeWavFile(const std::string& path, const WavData& data)
{
    const auto numChannels = uint32_t(data.channels.size());
    const auto dataSize = uint32_t(data.numFrames() * numChannels * sizeof(float));
    std::vector<char> bytes;
    bytes.reserve(size_t(dataSize) + 44);
    const auto tag = [&](const char* text) { bytes.insert(bytes.end(), text, text + 4); };

    tag("RIFF");
    append(bytes, uint32_t(36 + dataSize));
    tag("WAVE");
    tag("fmt ");
    append(bytes, uint32_t(16));
    append(bytes, uint16_t(kFloat));
    append(bytes, uint16_t(numChannels));
    append(bytes, uint32_t(data.sampleRate));
    append(bytes, uint32_t(uint32_t(data.sampleRate) * numChannels * sizeof(float)));
    append(bytes, uint16_t(numChannels * sizeof(float)));
    append(bytes, uint16_t(32));
    tag("data");
    append(bytes, dataSize);
    for (size_t i = 0; i < data.numFrames(); ++i)
        for (const auto& channel : data.channels)
            append(bytes, channel[i]);

    std::ofstream file(pathFromUtf8(path), std::ios::binary);
    if (!file.write(bytes.data(), std::streamsize(bytes.size())))
        return Status::failure("Cannot write \"" + path + "\"");
    return Status::success();
}

} // namespace gtr

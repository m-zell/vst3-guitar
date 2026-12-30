#pragma once

#include "gtr/core/AudioBuffer.h"
#include "gtr/core/ModuleRegistry.h"
#include "gtr/ir/IRLoader.h"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace test
{

using Signal = std::vector<float>;

inline Signal sine(double frequency, double amplitude, double sampleRate, int length)
{
    Signal result(static_cast<size_t>(length));
    for (size_t i = 0; i < result.size(); ++i)
        result[i] = float(amplitude * std::sin(2 * 3.14159265358979 * frequency * double(i) / sampleRate));
    return result;
}

/** White noise between -amplitude and amplitude, the same on every system. */
inline Signal noise(float amplitude, int length, uint32_t seed = 1)
{
    Signal result(static_cast<size_t>(length));
    for (auto& sample : result)
    {
        seed = seed * 1664525u + 1013904223u;
        sample = amplitude * (float(seed >> 8) / float(1u << 23) - 1.0f);
    }
    return result;
}

/** A decaying string with many harmonics. */
inline Signal pluck(double frequency, double sampleRate, int length)
{
    Signal result(static_cast<size_t>(length));
    for (size_t i = 0; i < result.size(); ++i)
    {
        const auto time = double(i) / sampleRate;
        double sum = 0;
        for (int harmonic = 1; harmonic <= 12; ++harmonic)
            sum += std::sin(2 * 3.14159265358979 * frequency * harmonic * time + harmonic) *
                   std::exp(-time * (1.0 + 0.6 * harmonic)) / harmonic;
        result[i] = float(0.2 * sum);
    }
    return result;
}

inline double rms(const Signal& signal, size_t start = 0)
{
    double sum = 0;
    for (size_t i = start; i < signal.size(); ++i)
        sum += double(signal[i]) * signal[i];
    return std::sqrt(sum / double(signal.size() - start));
}

inline float peak(const Signal& signal, size_t start = 0)
{
    float result = 0;
    for (size_t i = start; i < signal.size(); ++i)
        result = std::max(result, std::abs(signal[i]));
    return result;
}

/** Amplitude of one frequency. */
inline double amplitudeAt(const Signal& signal, double frequency, double sampleRate, size_t start = 0)
{
    double real = 0, imaginary = 0, weight = 0;
    const auto length = double(signal.size() - start);
    for (size_t i = start; i < signal.size(); ++i)
    {
        const auto position = double(i - start);
        const auto window = 0.5 - 0.5 * std::cos(2 * 3.14159265358979 * position / length);
        const auto angle = 2 * 3.14159265358979 * frequency * position / sampleRate;
        real += window * signal[i] * std::cos(angle);
        imaginary += window * signal[i] * std::sin(angle);
        weight += window;
    }
    return 2 * std::sqrt(real * real + imaginary * imaginary) / weight;
}

inline double toDb(double gain)
{
    return 20 * std::log10(std::max(gain, 1e-12));
}

/** Runs both channels with the same signal through a module and returns the left one. */
inline Signal run(gtr::IAudioModule& module, const Signal& input, int blockSize = 64)
{
    auto left = input, right = input;
    for (int start = 0; start < int(input.size()); start += blockSize)
    {
        gtr::AudioBuffer buffer(left.data() + start, right.data() + start, std::min(blockSize, int(input.size()) - start));
        module.process(buffer);
    }
    return left;
}

inline const gtr::ModuleRegistry& builtinRegistry()
{
    static const auto registry = []
    {
        gtr::ModuleRegistry result;
        gtr::registerBuiltinModules(result);
        return result;
    }();
    return registry;
}

/** A file in the temporary folder that disappears at the end of the test. */
class TemporaryFile
{
public:
    explicit TemporaryFile(const std::string& name)
        : location(std::filesystem::temp_directory_path() / ("guitar_" + std::to_string(uintptr_t(this)) + "_" + name))
    {
    }
    ~TemporaryFile()
    {
        std::error_code ignored;
        std::filesystem::remove(location, ignored);
    }
    [[nodiscard]] std::string path() const
    {
        const auto text = location.u8string();
        return {text.begin(), text.end()};
    }

private:
    std::filesystem::path location;
};

} // namespace test

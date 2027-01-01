#include "gtr/dsp/LevelStage.h"

#include "gtr/dsp/Math.h"

#include <algorithm>
#include <cmath>

namespace gtr
{

const ModuleInfo& InputLevel::moduleInfo()
{
    static const ModuleInfo info{"engine.input", "Input", ModuleCategory::Utility};
    return info;
}

InputLevel::InputLevel() : LevelStage(moduleInfo(), -24, 24, -1000) {}

const ModuleInfo& MasterOutput::moduleInfo()
{
    static const ModuleInfo info{"engine.master_output", "Master Output", ModuleCategory::Utility};
    return info;
}

MasterOutput::MasterOutput() : LevelStage(moduleInfo(), -60, 12, -60) {}

LevelStage::LevelStage(const ModuleInfo& info, float minimum, float maximum, float silenceLevel)
    : ModuleBase(info), silence(silenceLevel), level(add(ParameterInfo::continuous("level", "Level", minimum, maximum, 0, "dB")))
{
}

void LevelStage::prepare(double sampleRate, int)
{
    gain.prepare(sampleRate, 0.02);
    reset();
}

void LevelStage::reset() noexcept
{
    gain.restart();
}

void LevelStage::process(AudioBuffer& buffer) noexcept
{
    gain.setTarget(levelToGain(level.get(), silence));
    std::array<float, size_t(kNumChannels)> highest{};
    for (int i = 0; i < buffer.numFrames(); ++i)
    {
        const auto factor = gain.next();
        for (int channel = 0; channel < kNumChannels; ++channel)
        {
            auto& sample = buffer.channel(channel)[i];
            sample *= factor;
            highest[size_t(channel)] = std::max(highest[size_t(channel)], std::abs(sample));
        }
    }
    // Only this thread raises the value and only the reader clears it, so a peak above the last one is never lost
    for (size_t channel = 0; channel < highest.size(); ++channel)
        if (highest[channel] > peaks[channel].load(std::memory_order_relaxed))
            peaks[channel].store(highest[channel], std::memory_order_relaxed);
}

std::array<float, size_t(kNumChannels)> LevelStage::takePeaks() noexcept
{
    std::array<float, size_t(kNumChannels)> result{};
    for (size_t channel = 0; channel < result.size(); ++channel)
        result[channel] = peaks[channel].exchange(0.0f, std::memory_order_relaxed);
    return result;
}

} // namespace gtr

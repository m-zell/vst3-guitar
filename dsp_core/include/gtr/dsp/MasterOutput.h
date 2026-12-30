#pragma once

#include "gtr/core/IAudioModule.h"
#include "gtr/dsp/Smoothing.h"

#include <array>
#include <atomic>

namespace gtr
{

/**
    Volume and level meter of the main bus. The engine runs it behind the graph, so it changes neither the balance of the
    paths nor their distortion. The auxiliary buses do not pass through it.
*/
class MasterOutput final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo();
    MasterOutput();

    void prepare(double sampleRate, int maxBlockSize) override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;

    /** The highest level of the left and right channel since the last call, 1 is full scale. For one reader on any
        thread other than the audio thread. */
    [[nodiscard]] std::array<float, size_t(kNumChannels)> takePeaks() noexcept;

private:
    static constexpr float kSilence = -60.0f;

    ParameterRef<float> level;
    LinearRamp gain;
    std::array<std::atomic<float>, size_t(kNumChannels)> peaks{};
};

} // namespace gtr

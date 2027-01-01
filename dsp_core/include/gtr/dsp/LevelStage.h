#pragma once

#include "gtr/core/IAudioModule.h"
#include "gtr/dsp/Smoothing.h"

#include <array>
#include <atomic>

namespace gtr
{

/** Volume with a level meter behind it. The engine runs one in front of the graph and one behind it. */
class LevelStage : public ModuleBase
{
public:
    void prepare(double sampleRate, int maxBlockSize) override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;

    /** The highest level of the left and right channel since the last call, 1 is full scale. For one reader on any
        thread other than the audio thread. */
    [[nodiscard]] std::array<float, size_t(kNumChannels)> takePeaks() noexcept;

protected:
    /** Levels from `silence` downwards mean no sound at all. */
    LevelStage(const ModuleInfo& info, float minimum, float maximum, float silence);

private:
    const float silence;
    ParameterRef<float> level;
    LinearRamp gain;
    std::array<std::atomic<float>, size_t(kNumChannels)> peaks{};
};

/**
    Adapts the plugin to the guitar and the audio interface. The distortion reacts to the level. Modules that
    listen to the guitar get it from in front of this stage, so the threshold of a gate stays valid. It belongs to the instrument and not to the sound, so templates leave it alone.
*/
class InputLevel final : public LevelStage
{
public:
    static const ModuleInfo& moduleInfo();
    InputLevel();
};

/** The volume of the main bus. It runs behind the graph, so it changes neither the balance of the paths nor their
    distortion. The auxiliary buses do not pass through it. */
class MasterOutput final : public LevelStage
{
public:
    static const ModuleInfo& moduleInfo();
    MasterOutput();
};

} // namespace gtr

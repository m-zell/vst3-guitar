#pragma once

#include "gtr/core/IAudioModule.h"
#include "gtr/dsp/Smoothing.h"

namespace gtr
{

/** Ends a parallel path: level, pan, polarity and mute before the paths are summed. */
class PathStrip final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo();
    explicit PathStrip(const ModuleContext&);

    void prepare(double sampleRate, int maxBlockSize) override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;

private:
    static constexpr float kSilence = -60.0f;

    void updateTargets() noexcept;

    ParameterRef<float> level, pan;
    ParameterRef<bool> invert, mute;
    LinearRamp left, right;
};

} // namespace gtr

#include "PathStrip.h"

#include "gtr/core/ModuleRegistry.h"
#include "gtr/dsp/Math.h"

namespace gtr
{

const ModuleInfo& PathStrip::moduleInfo()
{
    static const ModuleInfo info{"utility.path", "Path Strip", ModuleCategory::Utility};
    return info;
}

PathStrip::PathStrip(const ModuleContext&)
    : ModuleBase(moduleInfo()), level(add(ParameterInfo::continuous("level", "Level", kSilence, 12, 0, "dB"))),
      pan(add(ParameterInfo::continuous("pan", "Pan", -100, 100, 0, "%"))),
      invert(add(ParameterInfo::toggle("invert", "Phase Invert", false))), mute(add(ParameterInfo::toggle("mute", "Mute", false)))
{
}

void PathStrip::prepare(double sampleRate, int)
{
    left.prepare(sampleRate, 0.02);
    right.prepare(sampleRate, 0.02);
    reset();
}

void PathStrip::reset() noexcept
{
    left.restart();
    right.restart();
}

void PathStrip::updateTargets() noexcept
{
    // Balance law: the centre leaves the signal untouched, a side fades out the other one
    const auto gain = mute.get() ? 0.0f : levelToGain(level.get(), kSilence) * (invert.get() ? -1.0f : 1.0f);
    const auto position = pan.get() * 0.01f;
    left.setTarget(gain * std::min(1.0f, 1.0f - position));
    right.setTarget(gain * std::min(1.0f, 1.0f + position));
}

void PathStrip::process(AudioBuffer& buffer) noexcept
{
    updateTargets();
    auto* l = buffer.channel(0);
    auto* r = buffer.channel(1);
    for (int i = 0; i < buffer.numFrames(); ++i)
    {
        l[i] *= left.next();
        r[i] *= right.next();
    }
}

void registerPathStrip(ModuleRegistry& registry)
{
    registry.add<PathStrip>();
}

} // namespace gtr

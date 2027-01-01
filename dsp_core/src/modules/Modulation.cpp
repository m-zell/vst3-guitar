#include "Modulation.h"

#include "gtr/core/ModuleRegistry.h"

namespace gtr
{

// ================= Chorus =================

const ModuleInfo& Chorus::moduleInfo()
{
    static const ModuleInfo info{"effect.chorus", "Chorus", ModuleCategory::Effect, 50};
    return info;
}

Chorus::Chorus(const ModuleContext&)
    : ModuleBase(moduleInfo()),
      rate(add(ParameterInfo::continuous("rate", "Rate", 0.05f, 8, 0.8f, "Hz", ParameterScale::Logarithmic))),
      depth(add(ParameterInfo::continuous("depth", "Depth", 0, 100, 40, "%"))),
      mix(add(ParameterInfo::continuous("mix", "Dry/Wet Mix", 0, 100, 40, "%")))
{
}

namespace
{
constexpr float kChorusCenterMs = 9.0f, kChorusDepthMs = 5.0f;
constexpr float kFlangerShortestMs = 0.25f, kFlangerDepthMs = 6.0f;
} // namespace

void Chorus::prepare(double newSampleRate, int)
{
    sampleRate = newSampleRate;
    lfo.prepare(sampleRate);
    delay.prepare(int(sampleRate * 0.001 * (kChorusCenterMs + kChorusDepthMs)) + 4);
    darkening.setCutoff(sampleRate, 7000);
    depthRamp.prepare(sampleRate, 0.05);
    mixRamp.prepare(sampleRate, 0.02);
    reset();
}

void Chorus::reset() noexcept
{
    lfo.reset();
    delay.reset();
    darkening.reset();
    depthRamp.restart();
    mixRamp.restart();
}

void Chorus::process(AudioBuffer& buffer) noexcept
{
    lfo.setRate(rate.get());
    // The same width in time would sound out of tune at fast rates, so the depth shrinks with the rate
    const auto width = kChorusDepthMs * depth.get() * 0.01f / std::max(1.0f, rate.get());
    depthRamp.setTarget(width);
    mixRamp.setTarget(mix.get() * 0.01f);
    const auto samplesPerMs = float(sampleRate * 0.001);

    for (int i = 0; i < buffer.numFrames(); ++i)
    {
        const auto deviation = depthRamp.next();
        const auto wet = mixRamp.next();
        for (int channel = 0; channel < kNumChannels; ++channel)
        {
            auto& sample = buffer.channel(channel)[i];
            delay.write(channel, sample);
            const auto time = samplesPerMs * (kChorusCenterMs + deviation * lfo.value(channel));
            const auto delayed = darkening.lowPass(channel, delay.read(channel, time));
            sample += wet * (delayed - sample);
        }
        delay.advance();
        lfo.advance();
    }
}

// ================= Flanger =================

const ModuleInfo& Flanger::moduleInfo()
{
    static const ModuleInfo info{"effect.flanger", "Flanger", ModuleCategory::Effect, 60};
    return info;
}

Flanger::Flanger(const ModuleContext&)
    : ModuleBase(moduleInfo()),
      rate(add(ParameterInfo::continuous("rate", "Rate", 0.03f, 5, 0.25f, "Hz", ParameterScale::Logarithmic))),
      depth(add(ParameterInfo::continuous("depth", "Depth", 0, 100, 60, "%"))),
      feedback(add(ParameterInfo::continuous("feedback", "Feedback", -95, 95, 50, "%"))),
      mix(add(ParameterInfo::continuous("mix", "Mix", 0, 100, 50, "%")))
{
}

void Flanger::prepare(double newSampleRate, int)
{
    sampleRate = newSampleRate;
    lfo.prepare(sampleRate);
    delay.prepare(int(sampleRate * 0.001 * (kFlangerShortestMs + kFlangerDepthMs)) + 4);
    depthRamp.prepare(sampleRate, 0.05);
    feedbackRamp.prepare(sampleRate, 0.02);
    mixRamp.prepare(sampleRate, 0.02);
    reset();
}

void Flanger::reset() noexcept
{
    lfo.reset();
    delay.reset();
    depthRamp.restart();
    feedbackRamp.restart();
    mixRamp.restart();
}

void Flanger::process(AudioBuffer& buffer) noexcept
{
    lfo.setRate(rate.get());
    depthRamp.setTarget(depth.get() * 0.01f);
    feedbackRamp.setTarget(feedback.get() * 0.01f);
    mixRamp.setTarget(mix.get() * 0.01f);
    const auto samplesPerMs = float(sampleRate * 0.001);

    for (int i = 0; i < buffer.numFrames(); ++i)
    {
        const auto width = depthRamp.next(), returned = feedbackRamp.next(), wet = mixRamp.next();
        for (int channel = 0; channel < kNumChannels; ++channel)
        {
            auto& sample = buffer.channel(channel)[i];
            // The delay is read before writing, so the newest value in the line is one sample old
            const auto sweep = 0.5f + 0.5f * lfo.value(channel);
            const auto time = samplesPerMs * (kFlangerShortestMs + kFlangerDepthMs * width * sweep);
            const auto delayed = delay.read(channel, std::max(2.0f, time));
            // Clipping only above full scale keeps strong resonances from running away
            delay.write(channel, 4.0f * softClip((sample + returned * delayed) * 0.25f));
            sample += wet * (delayed - sample);
        }
        delay.advance();
        lfo.advance();
    }
}

void registerModulation(ModuleRegistry& registry)
{
    registry.add<Chorus>();
    registry.add<Flanger>();
}

} // namespace gtr

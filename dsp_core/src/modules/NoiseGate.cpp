#include "NoiseGate.h"

#include "gtr/core/ModuleRegistry.h"

#include <algorithm>
#include <cmath>

namespace gtr
{

namespace
{

constexpr double kMeterSeconds = 0.3;

} // namespace

const ModuleInfo& NoiseGate::moduleInfo()
{
    static const ModuleInfo info{"effect.noise_gate", "Noise Gate", ModuleCategory::Effect, 10};
    return info;
}

// The shortest hold still bridges the zero crossings of the lowest notes
NoiseGate::NoiseGate(const ModuleContext&)
    : ModuleBase(moduleInfo()), threshold(add(ParameterInfo::continuous("threshold", "Threshold", -90, -20, -50, "dB"))),
      hysteresis(add(ParameterInfo::continuous("hysteresis", "Hysteresis", 0, 20, 6, "dB"))),
      attack(add(ParameterInfo::continuous("attack", "Attack", 0.1f, 100, 1, "ms", ParameterScale::Logarithmic))),
      hold(add(ParameterInfo::continuous("hold", "Hold", 15, 500, 20, "ms", ParameterScale::Logarithmic))),
      release(add(ParameterInfo::continuous("release", "Release", 5, 1000, 30, "ms", ParameterScale::Logarithmic))),
      reduction(add(ParameterInfo::continuous("reduction", "Reduction", 6, 100, 100, "dB"))),
      muteDetection(add(ParameterInfo::toggle("mute_detection", "Mute Detection", true))),
      muteDrop(add(ParameterInfo::continuous("mute_drop", "Mute Drop", 12, 48, 24, "dB"))),
      muteMemory(add(ParameterInfo::continuous("mute_memory", "Mute Memory", 100, 3000, 500, "ms", ParameterScale::Logarithmic)))
{
}

void NoiseGate::prepare(double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    gains.assign(size_t(maxBlockSize), 0.0f);
    rumble.set(BiquadCoefficients::highPass(sampleRate, 120));
    hiss.setCutoff(sampleRate, 4000);
    reset();
}

void NoiseGate::reset() noexcept
{
    rumble.reset();
    hiss.reset();
    recent = 0.0f;
    isOpen = false;
    samplesToHold = 0;
    gain = 0.0f;
    gainsReady = 0;
    meter = 0.0f;
    shownLevel.store(0.0f, std::memory_order_relaxed);
    shownOpen.store(false, std::memory_order_relaxed);
}

void NoiseGate::listen(const AudioBuffer& guitar) noexcept
{
    const auto openAt = decibelsToGain(threshold.get());
    const auto distance = decibelsToGain(-hysteresis.get());
    const auto drop = muteDetection.get() ? decibelsToGain(-muteDrop.get()) : 0.0f;
    const auto recentFactor = float(std::pow(10.0, -1.0 / (sampleRate * 0.001 * double(muteMemory.get())))); // 20 dB
    const auto floor = decibelsToGain(-reduction.get());
    const auto holdLength = int(sampleRate * 0.001 * double(hold.get()));
    const auto attackStep = float(1.0 / (sampleRate * 0.001 * double(attack.get())));
    const auto releaseFactor = float(std::pow(10.0, -3.0 / (sampleRate * 0.001 * double(release.get())))); // 60 dB

    float loudest = 0.0f;
    for (int i = 0; i < guitar.numFrames(); ++i)
    {
        float level = 0.0f;
        for (int channel = 0; channel < kNumChannels; ++channel)
            level = std::max(level, std::abs(hiss.lowPass(channel, rumble.process(channel, guitar.channel(channel)[i]))));
        recent = std::max(level, recent * recentFactor);
        // A new note always reaches the recent level, so it can open the gate with any combination of the settings
        const auto openLevel = std::max(openAt, recent * std::min(0.7f, drop / distance));
        const auto closeLevel = std::max(openAt * distance, recent * drop);
        loudest = std::max(loudest, level);
        if (level >= (isOpen ? closeLevel : openLevel))
        {
            isOpen = true;
            samplesToHold = holdLength;
        }
        else if (isOpen && --samplesToHold <= 0)
            isOpen = false;

        gain = isOpen ? std::min(1.0f, gain + attackStep) : std::max(gain * releaseFactor, std::min(floor, gain + attackStep));
        gains[size_t(i)] = gain;
    }
    gainsReady = guitar.numFrames();

    meter = std::max(loudest, meter * float(std::exp(-guitar.numFrames() / (sampleRate * kMeterSeconds))));
    shownLevel.store(meter, std::memory_order_relaxed);
    shownOpen.store(isOpen, std::memory_order_relaxed);
}

void NoiseGate::process(AudioBuffer& buffer) noexcept
{
    if (gainsReady != buffer.numFrames())
        listen(buffer); // used on its own, without a rig around it
    gainsReady = 0;
    for (int channel = 0; channel < kNumChannels; ++channel)
        for (int i = 0; i < buffer.numFrames(); ++i)
            buffer.channel(channel)[i] *= gains[size_t(i)];
}

std::string NoiseGate::status() const
{
    const auto level = shownLevel.load(std::memory_order_relaxed);
    const auto guitar = level < 1e-5f ? std::string("silent") : std::to_string(std::lround(20 * std::log10(level))) + " dB";
    return std::string(shownOpen.load(std::memory_order_relaxed) ? "Gate open" : "Gate closed") + ".  Guitar: " + guitar +
           ".  Mute the strings and set the threshold a little above the level shown here.";
}

void registerNoiseGate(ModuleRegistry& registry)
{
    registry.add<NoiseGate>();
}

} // namespace gtr

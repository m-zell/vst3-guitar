#include "Distortion.h"

#include "gtr/core/ModuleRegistry.h"

namespace gtr
{

namespace
{

float hardClip(float x) noexcept
{
    // Straight up to 0.7 with a short bend, like diodes to ground behind a small resistor
    constexpr float knee = 0.7f, room = 0.3f;
    const auto size = std::abs(x);
    if (size <= knee)
        return x;
    return std::copysign(knee + room * softClip((size - knee) / room), x);
}

} // namespace

const ModuleInfo& Distortion::moduleInfo()
{
    static const ModuleInfo info{"effect.distortion", "Heavy Distortion", ModuleCategory::Effect, 30};
    return info;
}

Distortion::Distortion(const ModuleContext&)
    : ModuleBase(moduleInfo()), gain(add(ParameterInfo::continuous("gain", "Gain", 0, 10, 6))),
      tight(add(ParameterInfo::continuous("tight", "Tight", 20, 500, 110, "Hz", ParameterScale::Logarithmic))),
      low(add(ParameterInfo::continuous("low", "Low", -15, 15, 0, "dB"))),
      mid(add(ParameterInfo::continuous("mid", "Mid", -15, 15, 0, "dB"))),
      high(add(ParameterInfo::continuous("high", "High", -15, 15, 0, "dB"))),
      level(add(ParameterInfo::continuous("level", "Level", -40, 6, -12, "dB"))), oversampling(add(Oversampler::parameter()))
{
}

void Distortion::prepare(double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    oversampler.prepare(maxBlockSize);
    drive.prepare(sampleRate, 0.02);
    output.prepare(sampleRate, 0.02);
    reset();
}

void Distortion::reset() noexcept
{
    oversampler.reset();
    for (auto* filter : {&lowCut, &lowShelf, &midPeak, &highShelf})
        filter->reset();
    for (auto* filter : {&softInput, &softOutput, &hardInput, &hardOutput})
        filter->reset();
    for (auto* value : {&tightValue, &lowValue, &midValue, &highValue})
        value->invalidate();
    drive.restart();
    output.restart();
}

void Distortion::process(AudioBuffer& buffer) noexcept
{
    const auto factor = Oversampler::factorFor(oversampling.get(), 4, sampleRate);
    const auto raisedRate = sampleRate * factor;

    drive.setTarget(decibelsToGain(6.0f + 4.0f * gain.get())); // 6 to 46 dB in front of the first stage
    output.setTarget(decibelsToGain(level.get()));
    softInput.setCutoff(raisedRate, 9000);
    softOutput.setCutoff(raisedRate, 30);
    hardInput.setCutoff(raisedRate, 6500);
    hardOutput.setCutoff(raisedRate, 15);

    if (tightValue.advance(tight.get()))
        lowCut.set(BiquadCoefficients::highPass(sampleRate, tightValue.value()));
    if (lowValue.advance(low.get()))
        lowShelf.set(BiquadCoefficients::lowShelf(sampleRate, 130, lowValue.value()));
    if (midValue.advance(mid.get()))
        midPeak.set(BiquadCoefficients::peak(sampleRate, 750, 0.7, midValue.value()));
    if (highValue.advance(high.get()))
        highShelf.set(BiquadCoefficients::highShelf(sampleRate, 3200, highValue.value()));

    // The offset clips the half-waves unevenly. Without a signal nothing may remain of it, or switching on would thump
    constexpr float offset = 0.25f;
    const auto rest = softClip(offset);

    lowCut.process(buffer);
    oversampler.process(buffer, factor,
                        [&](AudioBuffer& signal) noexcept
                        {
                            for (int i = 0; i < signal.numFrames(); ++i)
                            {
                                const auto amount = i % factor == 0 ? drive.next() : drive.value();
                                for (int channel = 0; channel < kNumChannels; ++channel)
                                {
                                    auto& sample = signal.channel(channel)[i];
                                    const auto x = amount * softInput.lowPass(channel, sample);
                                    const auto soft = softOutput.highPass(channel, softClip(x + offset) - rest);
                                    const auto hard = hardClip(5.0f * hardInput.lowPass(channel, soft));
                                    sample = hardOutput.highPass(channel, hard);
                                }
                            }
                        });

    for (int i = 0; i < buffer.numFrames(); ++i)
    {
        const auto volume = output.next();
        for (int channel = 0; channel < kNumChannels; ++channel)
        {
            auto& sample = buffer.channel(channel)[i];
            sample = volume * highShelf.process(channel, midPeak.process(channel, lowShelf.process(channel, sample)));
        }
    }
}

void registerDistortion(ModuleRegistry& registry)
{
    registry.add<Distortion>();
}

} // namespace gtr

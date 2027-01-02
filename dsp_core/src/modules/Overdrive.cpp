#include "Overdrive.h"

#include "gtr/core/ModuleRegistry.h"

namespace gtr
{

const ModuleInfo& Overdrive::moduleInfo()
{
    static const ModuleInfo info{"effect.overdrive", "Overdrive", ModuleCategory::Effect, 20};
    return info;
}

Overdrive::Overdrive(const ModuleContext&)
    : ModuleBase(moduleInfo()), drive(add(ParameterInfo::continuous("drive", "Drive", 0, 10, 4))),
      tone(add(ParameterInfo::continuous("tone", "Tone", 0, 10, 5))),
      level(add(ParameterInfo::continuous("level", "Level", -30, 12, 0, "dB"))), oversampling(add(Oversampler::parameter()))
{
}

void Overdrive::prepare(double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    oversampler.prepare(maxBlockSize);
    gain.prepare(sampleRate, 0.02);
    output.prepare(sampleRate, 0.02);
    reset();
}

void Overdrive::reset() noexcept
{
    oversampler.reset();
    bassSplit.reset();
    feedbackCapacitor.reset();
    toneFilter.reset();
    presence.reset();
    toneValue.invalidate();
    gain.restart();
    output.restart();
}

void Overdrive::process(AudioBuffer& buffer) noexcept
{
    const auto factor = Oversampler::factorFor(oversampling.get(), 4, sampleRate);

    // The feedback resistor from 51k to 551k over 4.7k to ground gives gains from 12 to 118. The capacitor across
    // the diodes darkens high gains, the one to ground keeps the bass out of the clipping.
    const auto position = drive.get() * 0.1f;
    const auto resistance = 51e3 + 500e3 * double(audioTaper(position));
    gain.setTarget(float(resistance / 4.7e3));
    bassSplit.setCutoff(sampleRate * factor, 720.0);
    feedbackCapacitor.setCutoff(sampleRate * factor, std::min(1.0 / (2.0 * kPi * resistance * 51e-12), 20000.0));
    output.setTarget(0.6f * decibelsToGain(level.get()));

    if (toneValue.advance(tone.get()))
    {
        const auto t = double(toneValue.value()) * 0.1;
        toneFilter.setCutoff(sampleRate, 720.0 * std::pow(9.0, t));
        presence.set(BiquadCoefficients::highShelf(sampleRate, 1800, 9.0 * t - 1.5));
    }

    oversampler.process(buffer, factor,
                        [&](AudioBuffer& signal) noexcept
                        {
                            for (int i = 0; i < signal.numFrames(); ++i)
                            {
                                const auto amount = i % factor == 0 ? gain.next() : gain.value();
                                for (int channel = 0; channel < kNumChannels; ++channel)
                                {
                                    auto& sample = signal.channel(channel)[i];
                                    // Diodes conduct at about 0.6 V, the clean signal always passes beside them
                                    const auto x =
                                        amount * feedbackCapacitor.lowPass(channel, bassSplit.highPass(channel, sample));
                                    sample += 0.45f * softClip(x * 1.6f);
                                }
                            }
                        });

    for (int i = 0; i < buffer.numFrames(); ++i)
    {
        const auto volume = output.next();
        for (int channel = 0; channel < kNumChannels; ++channel)
        {
            auto& sample = buffer.channel(channel)[i];
            sample = volume * presence.process(channel, toneFilter.lowPass(channel, sample));
        }
    }
}

void registerOverdrive(ModuleRegistry& registry)
{
    registry.add<Overdrive>();
}

} // namespace gtr

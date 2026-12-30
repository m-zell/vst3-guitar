#include "Amplifiers.h"

namespace gtr
{

const ModuleInfo& CleanAmp::moduleInfo()
{
    static const ModuleInfo info{"amp.american_clean", "American Clean/Edge", ModuleCategory::Amplifier};
    return info;
}

CleanAmp::CleanAmp(const ModuleContext&)
    : ModuleBase(moduleInfo()), volume(add(ParameterInfo::continuous("volume", "Volume", 0, 10, 4))),
      treble(add(ParameterInfo::continuous("treble", "Treble", 0, 10, 6))),
      middle(add(ParameterInfo::continuous("middle", "Middle", 0, 10, 5))),
      bass(add(ParameterInfo::continuous("bass", "Bass", 0, 10, 4))),
      presence(add(ParameterInfo::continuous("presence", "Presence", 0, 10, 5))),
      bright(add(ParameterInfo::toggle("bright", "Bright", false))),
      level(add(ParameterInfo::continuous("level", "Output Level", -30, 12, 0, "dB"))),
      oversampling(add(Oversampler::parameter(1)))
{
}

void CleanAmp::prepare(double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    oversampler.prepare(maxBlockSize);
    volumeGain.prepare(sampleRate, 0.02);
    output.prepare(sampleRate, 0.02);
    reset();
}

void CleanAmp::reset() noexcept
{
    oversampler.reset();
    input.reset();
    recovery.reset();
    toneStack.reset();
    for (auto* filter : {&brightCap, &presenceShelf, &transformerLow})
        filter->reset();
    transformerHigh.reset();
    power.reset();
    preparedFactor = 0;
    volumeGain.restart();
    output.restart();
}

void CleanAmp::updateFilters(double raisedRate) noexcept
{
    // All of these must run, so no short-circuiting operators
    bool stackMoved = trebleValue.advance(treble.get() * 0.1f);
    stackMoved |= middleValue.advance(middle.get() * 0.1f);
    stackMoved |= bassValue.advance(audioTaper(bass.get() * 0.1f));
    if (stackMoved)
        toneStack.set(raisedRate, trebleValue.value(), middleValue.value(), bassValue.value());

    // The bright capacitor bridges the volume control, so it does less the further the control is opened
    bool brightMoved = volumeValue.advance(volume.get() * 0.1f);
    brightMoved |= brightValue.advance(bright.get() ? 1.0f : 0.0f);
    if (brightMoved)
        brightCap.set(BiquadCoefficients::highShelf(raisedRate, 2200, 9.0 * brightValue.value() * (1.0 - volumeValue.value())));

    if (presenceValue.advance(presence.get()))
        presenceShelf.set(BiquadCoefficients::highShelf(raisedRate, 3500, 1.4 * presenceValue.value() - 5.0));
}

void CleanAmp::process(AudioBuffer& buffer) noexcept
{
    const auto factor = Oversampler::factorFromIndex(oversampling.get());
    const auto raisedRate = sampleRate * factor;
    if (factor != preparedFactor)
    {
        preparedFactor = factor;
        input.set(raisedRate, {.gain = 1.6f, .bias = 0.1f, .lowCut = 25, .highCut = 16000});
        recovery.set(raisedRate, {.gain = 1.0f, .bias = 0.15f, .lowCut = 30, .highCut = 14000});
        transformerLow.set(BiquadCoefficients::highPass(raisedRate, 55, 0.8));
        transformerHigh.setCutoff(raisedRate, 11000);
        power.set(raisedRate, 0.22f);
        for (auto* value : {&volumeValue, &trebleValue, &middleValue, &bassValue, &presenceValue, &brightValue})
            value->invalidate();
    }
    updateFilters(raisedRate);

    volumeGain.setTarget(44.0f * audioTaper(volume.get() * 0.1f)); // makes up for the loss in the tone stack
    output.setTarget(0.6f * decibelsToGain(level.get()));

    oversampler.process(buffer, factor,
                        [&](AudioBuffer& signal) noexcept
                        {
                            for (int i = 0; i < signal.numFrames(); ++i)
                            {
                                const auto amount = i % factor == 0 ? volumeGain.next() : volumeGain.value();
                                for (int channel = 0; channel < kNumChannels; ++channel)
                                {
                                    auto& sample = signal.channel(channel)[i];
                                    auto x = toneStack.process(channel, input.process(channel, sample));
                                    x = recovery.process(channel, amount * brightCap.process(channel, x));
                                    x = power.process(channel, 1.2f * x);
                                    x = transformerLow.process(channel, transformerHigh.lowPass(channel, x));
                                    sample = presenceShelf.process(channel, x);
                                }
                            }
                        });

    for (int i = 0; i < buffer.numFrames(); ++i)
    {
        const auto gain = output.next();
        buffer.channel(0)[i] *= gain;
        buffer.channel(1)[i] *= gain;
    }
}

} // namespace gtr

#include "Amplifiers.h"

#include "gtr/core/ModuleRegistry.h"

namespace gtr
{

namespace
{
constexpr std::array<double, HighGainPreamp::kNumBands> kBandFrequencies{80, 240, 750, 2200, 6600};
constexpr float kLoopLevel = 0.3f; ///< Between the levels inside the amplifier and in the effects loop.
} // namespace

// ================= Preamp =================

const ModuleInfo& HighGainPreamp::moduleInfo()
{
    static const ModuleInfo info{.typeId = "preamp.modern_high_gain",
                                 .name = "High-Gain Preamp",
                                 .category = ModuleCategory::Preamp,
                                 .ampName = "Modern High-Gain",
                                 .powerAmp = "power.modern_high_gain"};
    return info;
}

HighGainPreamp::HighGainPreamp(const ModuleContext&)
    : ModuleBase(moduleInfo()), gain(add(ParameterInfo::continuous("gain", "Gain", 0, 10, 6))),
      bass(add(ParameterInfo::continuous("bass", "Bass", 0, 10, 4))),
      middle(add(ParameterInfo::continuous("middle", "Middle", 0, 10, 5))),
      treble(add(ParameterInfo::continuous("treble", "Treble", 0, 10, 6))),
      bands{add(ParameterInfo::continuous("eq_80", "EQ 80 Hz", -12, 12, 0, "dB")),
            add(ParameterInfo::continuous("eq_240", "EQ 240 Hz", -12, 12, 0, "dB")),
            add(ParameterInfo::continuous("eq_750", "EQ 750 Hz", -12, 12, 0, "dB")),
            add(ParameterInfo::continuous("eq_2200", "EQ 2.2 kHz", -12, 12, 0, "dB")),
            add(ParameterInfo::continuous("eq_6600", "EQ 6.6 kHz", -12, 12, 0, "dB"))},
      oversampling(add(Oversampler::parameter()))
{
}

void HighGainPreamp::prepare(double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    oversampler.prepare(maxBlockSize);
    gainRamp.prepare(sampleRate, 0.02);
    reset();
}

void HighGainPreamp::reset() noexcept
{
    oversampler.reset();
    tightness.reset();
    for (auto& stage : stages)
        stage.reset();
    toneStack.reset();
    for (auto& band : equalizer)
        band.reset();
    preparedFactor = 0;
    gainRamp.restart();
}

void HighGainPreamp::updateFilters(double raisedRate) noexcept
{
    bool stackMoved = trebleValue.advance(treble.get() * 0.1f);
    stackMoved |= middleValue.advance(middle.get() * 0.1f);
    stackMoved |= bassValue.advance(audioTaper(bass.get() * 0.1f));
    if (stackMoved)
        toneStack.set(raisedRate, trebleValue.value(), middleValue.value(), bassValue.value());

    for (size_t i = 0; i < bands.size(); ++i)
        if (bandValues[i].advance(bands[i].get()))
            equalizer[i].set(BiquadCoefficients::peak(raisedRate, kBandFrequencies[i], 0.9, bandValues[i].value()));
}

void HighGainPreamp::process(AudioBuffer& buffer) noexcept
{
    const auto factor = Oversampler::factorFor(oversampling.get(), 4, sampleRate);
    const auto raisedRate = sampleRate * factor;
    if (factor != preparedFactor)
    {
        preparedFactor = factor;
        // Little bass enters the cascade and it comes back behind it. That keeps fast low notes apart
        tightness.set(BiquadCoefficients::highPass(raisedRate, 110, 0.7));
        stages[0].set(raisedRate, {.gain = 2.5f, .bias = 0.1f, .lowCut = 60, .highCut = 14000});
        stages[1].set(raisedRate, {.gain = 1.0f, .bias = 0.15f, .lowCut = 40, .highCut = 11000});
        stages[2].set(raisedRate, {.gain = 3.0f, .bias = 0.45f, .lowCut = 25, .highCut = 9000});
        stages[3].set(raisedRate, {.gain = 2.0f, .bias = 0.1f, .lowCut = 20, .highCut = 9000});
        for (auto* value : {&bassValue, &middleValue, &trebleValue})
            value->invalidate();
        for (auto& value : bandValues)
            value.invalidate();
    }
    updateFilters(raisedRate);

    gainRamp.setTarget(0.5f + 60.0f * audioTaper(gain.get() * 0.1f));

    oversampler.process(buffer, factor,
                        [&](AudioBuffer& signal) noexcept
                        {
                            for (int i = 0; i < signal.numFrames(); ++i)
                            {
                                const auto next = i % factor == 0;
                                stages[1].setGain(next ? gainRamp.next() : gainRamp.value());
                                for (int channel = 0; channel < kNumChannels; ++channel)
                                {
                                    auto& sample = signal.channel(channel)[i];
                                    auto x = tightness.process(channel, sample);
                                    for (auto& stage : stages)
                                        x = stage.process(channel, x);
                                    x = toneStack.process(channel, x);
                                    for (auto& band : equalizer)
                                        x = band.process(channel, x);
                                    sample = kLoopLevel * x;
                                }
                            }
                        });
}

// ================= Power amp =================

const ModuleInfo& HighGainPowerAmp::moduleInfo()
{
    static const ModuleInfo info{"power.modern_high_gain", "High-Gain Power Amp", ModuleCategory::PowerAmp};
    return info;
}

HighGainPowerAmp::HighGainPowerAmp(const ModuleContext&)
    : ModuleBase(moduleInfo()), master(add(ParameterInfo::continuous("master", "Master", 0, 10, 4))),
      presence(add(ParameterInfo::continuous("presence", "Presence", 0, 10, 5))),
      level(add(ParameterInfo::continuous("level", "Output Level", -30, 12, 0, "dB"))),
      oversampling(add(Oversampler::parameter()))
{
}

void HighGainPowerAmp::prepare(double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    oversampler.prepare(maxBlockSize);
    masterGain.prepare(sampleRate, 0.02);
    output.prepare(sampleRate, 0.02);
    reset();
}

void HighGainPowerAmp::reset() noexcept
{
    oversampler.reset();
    for (auto* filter : {&presenceShelf, &resonance, &transformerLow})
        filter->reset();
    transformerHigh.reset();
    power.reset();
    preparedFactor = 0;
    masterGain.restart();
    output.restart();
}

void HighGainPowerAmp::process(AudioBuffer& buffer) noexcept
{
    const auto factor = Oversampler::factorFor(oversampling.get(), 2, sampleRate);
    const auto raisedRate = sampleRate * factor;
    if (factor != preparedFactor)
    {
        preparedFactor = factor;
        resonance.set(BiquadCoefficients::peak(raisedRate, 95, 0.8, 4.0));
        transformerLow.set(BiquadCoefficients::highPass(raisedRate, 45, 0.7));
        transformerHigh.setCutoff(raisedRate, 9500);
        power.set(raisedRate, 0.1f);
        presenceValue.invalidate();
    }
    if (presenceValue.advance(presence.get()))
        presenceShelf.set(BiquadCoefficients::highShelf(raisedRate, 3200, 1.6 * presenceValue.value() - 6.0));
    masterGain.setTarget((8.0f / kLoopLevel) * audioTaper(master.get() * 0.1f));
    output.setTarget(0.25f * decibelsToGain(level.get()));

    oversampler.process(buffer, factor,
                        [&](AudioBuffer& signal) noexcept
                        {
                            for (int i = 0; i < signal.numFrames(); ++i)
                            {
                                const auto volume = i % factor == 0 ? masterGain.next() : masterGain.value();
                                for (int channel = 0; channel < kNumChannels; ++channel)
                                {
                                    auto& sample = signal.channel(channel)[i];
                                    auto x = power.process(channel, volume * resonance.process(channel, sample));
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

void registerHighGainAmp(ModuleRegistry& registry)
{
    registry.add<HighGainPreamp>();
    registry.add<HighGainPowerAmp>();
}

} // namespace gtr

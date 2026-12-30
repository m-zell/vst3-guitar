#pragma once

#include "gtr/core/IAudioModule.h"
#include "gtr/dsp/Filters.h"
#include "gtr/dsp/Oversampler.h"
#include "gtr/dsp/Smoothing.h"
#include "gtr/dsp/ToneStack.h"
#include "gtr/dsp/TubeStage.h"

#include <array>

namespace gtr
{

/**
    Amplifiers consist of two modules, preamp and power amp. The connection between them is the effects loop, so every
    effect, and even parallel paths, can be placed there without special support in the graph.

    The signal in the loop is about as strong as that of a guitar, which suits all effects.
*/

/**
    Clean American combo: the passive tone stack sits before the volume control, with a lot of headroom behind it.
    It breaks up softly when the volume passes the middle.
*/
class CleanPreamp final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo();
    explicit CleanPreamp(const ModuleContext&);

    void prepare(double sampleRate, int maxBlockSize) override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;
    [[nodiscard]] int latencySamples() const noexcept override { return Oversampler::kLatency; }

private:
    void updateFilters(double raisedRate) noexcept;

    ParameterRef<float> volume, treble, middle, bass;
    ParameterRef<bool> bright;
    ParameterRef<int> oversampling;

    double sampleRate = 48000;
    int preparedFactor = 0;
    Oversampler oversampler;
    TubeStage input, recovery;
    ToneStack toneStack{ToneStackComponents::americanClean()};
    Biquad brightCap;
    BlockSmoother volumeValue, trebleValue, middleValue, bassValue, brightValue;
    LinearRamp volumeGain;
};

/** Power stage of the clean combo: loud, late to distort, with a supply that gives way under load. */
class CleanPowerAmp final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo();
    explicit CleanPowerAmp(const ModuleContext&);

    void prepare(double sampleRate, int maxBlockSize) override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;
    [[nodiscard]] int latencySamples() const noexcept override { return Oversampler::kLatency; }

private:
    ParameterRef<float> presence, level;
    ParameterRef<int> oversampling;

    double sampleRate = 48000;
    int preparedFactor = 0;
    Oversampler oversampler;
    Biquad presenceShelf, transformerLow;
    OnePole transformerHigh;
    PowerStage power;
    BlockSmoother presenceValue;
    LinearRamp output;
};

/** Modern high-gain head: a tight input, four cascaded triodes, the tone stack behind the distortion and a five-band
    graphic EQ in front of the effects loop. */
class HighGainPreamp final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo();
    explicit HighGainPreamp(const ModuleContext&);

    void prepare(double sampleRate, int maxBlockSize) override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;
    [[nodiscard]] int latencySamples() const noexcept override { return Oversampler::kLatency; }

    static constexpr int kNumBands = 5;

private:
    void updateFilters(double raisedRate) noexcept;

    ParameterRef<float> gain, bass, middle, treble;
    std::array<ParameterRef<float>, kNumBands> bands;
    ParameterRef<int> oversampling;

    double sampleRate = 48000;
    int preparedFactor = 0;
    Oversampler oversampler;
    Biquad tightness;
    std::array<TubeStage, 4> stages;
    ToneStack toneStack{ToneStackComponents::modernHighGain()};
    std::array<Biquad, kNumBands> equalizer;
    BlockSmoother bassValue, middleValue, trebleValue;
    std::array<BlockSmoother, kNumBands> bandValues;
    LinearRamp gainRamp;
};

/** Power stage of the high-gain head: stiff supply and a resonance that brings the bass back. The master volume sits
    behind the effects loop. */
class HighGainPowerAmp final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo();
    explicit HighGainPowerAmp(const ModuleContext&);

    void prepare(double sampleRate, int maxBlockSize) override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;
    [[nodiscard]] int latencySamples() const noexcept override { return Oversampler::kLatency; }

private:
    ParameterRef<float> master, presence, level;
    ParameterRef<int> oversampling;

    double sampleRate = 48000;
    int preparedFactor = 0;
    Oversampler oversampler;
    Biquad presenceShelf, resonance, transformerLow;
    OnePole transformerHigh;
    PowerStage power;
    BlockSmoother presenceValue;
    LinearRamp masterGain, output;
};

} // namespace gtr

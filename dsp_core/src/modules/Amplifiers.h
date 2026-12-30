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
    Clean American combo: the passive tone stack sits before the volume control, with a lot of headroom behind it.
    It breaks up softly when the volume passes the middle.
*/
class CleanAmp final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo();
    explicit CleanAmp(const ModuleContext&);

    void prepare(double sampleRate, int maxBlockSize) override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;
    [[nodiscard]] int latencySamples() const noexcept override { return Oversampler::kLatency; }

private:
    void updateFilters(double raisedRate) noexcept;

    ParameterRef<float> volume, treble, middle, bass, presence;
    ParameterRef<bool> bright;
    ParameterRef<float> level;
    ParameterRef<int> oversampling;

    double sampleRate = 48000;
    int preparedFactor = 0;
    Oversampler oversampler;
    TubeStage input, recovery;
    ToneStack toneStack{ToneStackComponents::americanClean()};
    Biquad brightCap, presenceShelf, transformerLow;
    OnePole transformerHigh;
    PowerStage power;
    BlockSmoother volumeValue, trebleValue, middleValue, bassValue, presenceValue, brightValue;
    LinearRamp volumeGain, output;
};

/**
    Modern high-gain head: a tight input, four cascaded triodes, the tone stack behind the distortion and a five-band
    graphic EQ in front of the power stage.
*/
class HighGainAmp final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo();
    explicit HighGainAmp(const ModuleContext&);

    void prepare(double sampleRate, int maxBlockSize) override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;
    [[nodiscard]] int latencySamples() const noexcept override { return Oversampler::kLatency; }

    static constexpr int kNumBands = 5;

private:
    void updateFilters(double raisedRate) noexcept;

    ParameterRef<float> gain, bass, middle, treble, presence, master;
    std::array<ParameterRef<float>, kNumBands> bands;
    ParameterRef<float> level;
    ParameterRef<int> oversampling;

    double sampleRate = 48000;
    int preparedFactor = 0;
    Oversampler oversampler;
    Biquad tightness, presenceShelf, resonance, transformerLow;
    std::array<TubeStage, 4> stages;
    ToneStack toneStack{ToneStackComponents::modernHighGain()};
    std::array<Biquad, kNumBands> equalizer;
    OnePole transformerHigh;
    PowerStage power;
    BlockSmoother bassValue, middleValue, trebleValue, presenceValue;
    std::array<BlockSmoother, kNumBands> bandValues;
    LinearRamp gainRamp, masterGain, output;
};

} // namespace gtr

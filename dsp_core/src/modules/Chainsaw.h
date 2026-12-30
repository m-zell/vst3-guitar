#pragma once

#include "gtr/core/IAudioModule.h"
#include "gtr/dsp/Filters.h"
#include "gtr/dsp/NodalCircuit.h"
#include "gtr/dsp/Oversampler.h"
#include "gtr/dsp/Smoothing.h"

namespace gtr
{

/**
    Component-level model of the heavy metal pedal behind the Swedish death metal sound.

    Every stage solves the equations of its part of the circuit. The cuts between the stages are at the outputs of
    op-amps and at an op-amp input, where the next stage does not load the previous one. docs/CHAINSAW.md describes the
    circuit, where the values come from and what is assumed.
*/
class Chainsaw final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo();
    explicit Chainsaw(const ModuleContext&);

    void prepare(double sampleRate, int maxBlockSize) override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;
    [[nodiscard]] int latencySamples() const noexcept override { return Oversampler::kLatency; }

private:
    using Transistors = NodalCircuit<11, 7, 2, 4, 1>;
    using Diodes = NodalCircuit<5, 3, 1, 2, 1>;
    using Equaliser = NodalCircuit<10, 6, 2, 0, 1>;

    /** Op-amp with an asymmetric set of diodes in its feedback, which may also run into its supply voltage. */
    struct ClippingAmp
    {
        struct State
        {
            double leg = 0, feedback = 0, diodeVoltage = 0;
        };
        void build(double sampleRate, double distortionResistance) noexcept;
        double process(State& state, double input) const noexcept;
        [[nodiscard]] State restingState(double input) const noexcept { return {legCapacitor * input, 0, 0}; }

        double legCapacitor = 1, legConductance = 1, feedbackCapacitor = 1;
    };

    struct ChannelState
    {
        Transistors::State transistors;
        ClippingAmp::State clippingAmp;
        Diodes::State diodes;
        Equaliser::State equaliser;
    };

    static void describe(Transistors&, double sampleRate, double distortionResistance) noexcept;
    static void describe(Diodes&, double sampleRate) noexcept;
    static void describe(Equaliser&, double sampleRate, double low, double high) noexcept;
    void buildCircuits(double rate) noexcept;
    float processSample(ChannelState& state, float input) const noexcept;

    ParameterRef<float> distortion, low, high, level;
    ParameterRef<int> oversampling;

    double sampleRate = 48000;
    int currentFactor = 0;
    Oversampler oversampler;
    OnePole inputCapacitor, outputCapacitor;
    BlockSmoother distortionValue, lowValue, highValue;
    LinearRamp output;

    Transistors transistors;
    ClippingAmp clippingAmp;
    Diodes diodes;
    Equaliser equaliser;
    Transistors restingTransistors;

    ChannelState resting;
    std::array<ChannelState, kNumChannels> channels;
    bool channelsEqual = true; ///< A mono guitar arrives on both sides and is calculated only once.
};

} // namespace gtr

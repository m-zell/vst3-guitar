#include "Chainsaw.h"

#include "gtr/core/ModuleRegistry.h"

#include <algorithm>
#include <cmath>

namespace gtr
{

namespace
{

constexpr int kGround = -1;
constexpr double kSupply = 9.0;
constexpr double kDistortionPot = 250e3, kTonePot = 10e3;
constexpr double kPotEnd = 1.0; ///< Remaining resistance at the end of a track.

// The op-amps cannot reach their supply. The equaliser is calculated relative to half the supply.
constexpr double kLowestOutput = 1.2, kHighestOutput = 7.9;
constexpr double kLowestSwing = -3.3, kHighestSwing = 3.4;

constexpr double kSiliconSaturation = 2.52e-9, kSiliconSlope = 1.752 * 0.02585;
constexpr double kGermaniumSaturation = 2e-7, kGermaniumSlope = 1.3 * 0.02585;

constexpr double kFeedbackResistor = 220e3;
constexpr double kBufferGain = 0.95; ///< Source follower at the input.
constexpr float kOutputGain = 0.3f;  ///< Turns up to 4 V into a level that the next module can handle.

/** Tone pots are flat at both ends, because the equaliser reacts most strongly there. */
double toneTaper(double position) noexcept
{
    return position * position * (3.0 - 2.0 * position);
}

double distortionResistance(double position) noexcept
{
    return kDistortionPot * double(audioTaper(float(position)));
}

} // namespace

const ModuleInfo& Chainsaw::moduleInfo()
{
    static const ModuleInfo info{"effect.chainsaw", "Swedish Chainsaw", ModuleCategory::Effect, 40};
    return info;
}

Chainsaw::Chainsaw(const ModuleContext&)
    : ModuleBase(moduleInfo()), distortion(add(ParameterInfo::continuous("distortion", "Distortion", 0, 10, 10))),
      low(add(ParameterInfo::continuous("low", "Low", 0, 10, 10))),
      high(add(ParameterInfo::continuous("high", "High", 0, 10, 10))),
      level(add(ParameterInfo::continuous("level", "Level", 0, 10, 5))), oversampling(add(Oversampler::parameter()))
{
}

// Both transistor stages. The distortion pot shunts the signal between them.
void Chainsaw::describe(Transistors& circuit, double rate, double resistance) noexcept
{
    enum Node
    {
        Input,
        InputCoupled,
        Base1,
        Emitter1,
        Collector1,
        PotCoupled,
        InterstageCoupled,
        Base2,
        Emitter2,
        Collector2,
        Supply
    };
    circuit.begin(rate);
    circuit.input(0, Input, 500); // output resistance of the input buffer
    circuit.input(1, Supply, 1e3);
    circuit.capacitor(0, Supply, kGround, 47e-6);

    circuit.capacitor(1, Input, InputCoupled, 47e-9);
    circuit.resistor(InputCoupled, Base1, 22e3);
    circuit.resistor(Base1, kGround, 100e3);
    circuit.resistor(Collector1, Base1, 470e3);
    circuit.capacitor(2, Collector1, Base1, 100e-12);
    circuit.resistor(Supply, Collector1, 10e3);
    circuit.resistor(Emitter1, kGround, 22);
    circuit.transistor(0, Collector1, Base1, Emitter1, {1e-14, 300, 4, false});

    circuit.capacitor(3, Collector1, PotCoupled, 10e-6);
    circuit.resistor(PotCoupled, kGround, 150 + resistance + kPotEnd);

    circuit.capacitor(4, Collector1, InterstageCoupled, 47e-9);
    circuit.resistor(InterstageCoupled, Base2, 22e3);
    circuit.resistor(Base2, Supply, 100e3);
    circuit.resistor(Collector2, Base2, 470e3);
    circuit.capacitor(5, Collector2, Base2, 100e-12);
    circuit.resistor(Supply, Emitter2, 120);
    circuit.resistor(Collector2, kGround, 10e3);
    circuit.resistor(Collector2, Supply, 68e3);
    circuit.transistor(2, Collector2, Base2, Emitter2, {1e-14, 300, 4, true});

    circuit.output(0, Collector2);
    circuit.build();
}

// Germanium diodes in series block small signals, silicon diodes to ground limit large ones.
void Chainsaw::describe(Diodes& circuit, double rate) noexcept
{
    enum Node
    {
        Input,
        InputCoupled,
        Gated,
        Limited,
        OutputCoupled
    };
    circuit.begin(rate);
    circuit.input(0, Input, 10);
    circuit.capacitor(0, Input, InputCoupled, 1e-6);
    circuit.junction(0, InputCoupled, Gated, {kGermaniumSaturation, kGermaniumSlope, true});
    circuit.resistor(Gated, kGround, 10e3);
    circuit.resistor(Gated, Limited, 10e3);
    circuit.junction(1, Limited, kGround, {kSiliconSaturation, kSiliconSlope, true});
    circuit.capacitor(1, Limited, kGround, 1e-9);
    circuit.capacitor(2, Limited, OutputCoupled, 1e-6);
    circuit.resistor(OutputCoupled, kGround, 68e3);
    circuit.output(0, OutputCoupled);
    circuit.build();
}

// Each gyrator behaves like a coil of 330 ohms times its other resistor times its small capacitor. Together with the
// large capacitor it short-circuits one frequency, either the signal (cut) or the feedback of the op-amp (boost).
void Chainsaw::describe(Equaliser& circuit, double rate, double lowPosition, double highPosition) noexcept
{
    enum Node
    {
        Plus,
        Minus,
        LowWiper,
        HighWiper,
        FirstGyrator
    };
    circuit.begin(rate);
    circuit.input(0, Plus, 3.3e3);
    circuit.input(1, Minus, 3.3e3);
    // The 470 pF across the feedback resistor act far above the audio range (100 kHz) and are left out
    circuit.resistor(Plus, LowWiper, kTonePot * lowPosition + kPotEnd);
    circuit.resistor(LowWiper, Minus, kTonePot * (1 - lowPosition) + kPotEnd);
    circuit.resistor(Plus, HighWiper, kTonePot * highPosition + kPotEnd);
    circuit.resistor(HighWiper, Minus, kTonePot * (1 - highPosition) + kPotEnd);

    int node = FirstGyrator, capacitor = 0;
    const auto gyrator = [&](int wiper, double series, double small, double large)
    {
        const auto coil = node++, follower = node++;
        circuit.capacitor(capacitor++, wiper, coil, series);
        circuit.resistorToFollower(coil, follower, 330);
        circuit.capacitor(capacitor++, coil, follower, small);
        circuit.resistor(follower, kGround, large);
    };
    gyrator(LowWiper, 1.5e-6, 68e-9, 100e3);   // 87 Hz
    gyrator(HighWiper, 150e-9, 6.8e-9, 82e3);  // 958 Hz
    gyrator(HighWiper, 100e-9, 4.7e-9, 100e3); // 1278 Hz
    circuit.output(0, Plus, Minus);
    circuit.build();
}

void Chainsaw::ClippingAmp::build(double rate, double resistance) noexcept
{
    legCapacitor = 2.0 * 47e-9 * rate;
    legConductance = 1.0 / (47e3 + kDistortionPot - resistance + kPotEnd + 1.0 / legCapacitor);
    feedbackCapacitor = 2.0 * 100e-12 * rate;
}

double Chainsaw::ClippingAmp::process(State& state, double input) const noexcept
{
    // Unknown is the voltage between output and inverting input. The current through it is also the current of the leg
    // to ground: current(v) = offset - slope * v. The slope is 0 as long as the op-amp keeps both inputs equal.
    const auto solve = [&](double offset, double slope)
    {
        auto v = state.diodeVoltage;
        for (int iteration = 0; iteration < 40; ++iteration)
        {
            const auto single = kSiliconSaturation * std::exp(std::min(v / kSiliconSlope, 60.0));
            const auto pair = kSiliconSaturation * std::exp(std::min(-0.5 * v / kSiliconSlope, 60.0));
            const auto conductance = 1.0 / kFeedbackResistor + feedbackCapacitor + slope;
            const auto error = conductance * v - state.feedback + single - pair - offset;
            const auto step = error / (conductance + (single + 0.5 * pair) / kSiliconSlope);
            // Steps towards conduction must be short, because the exponential would overshoot
            const auto limited = std::clamp(step, -0.1, 0.1);
            v -= limited;
            if (std::abs(limited) < 1e-4) // the error is quadratic in the last step
                break;
        }
        return v;
    };

    const auto capacitorOffset = state.leg / legCapacitor;
    auto inverting = input;
    auto v = solve(legConductance * (input - capacitorOffset), 0.0);
    auto result = input + v;
    if (result < kLowestOutput || result > kHighestOutput)
    {
        result = std::clamp(result, kLowestOutput, kHighestOutput);
        v = solve(legConductance * (result - capacitorOffset), legConductance);
        inverting = result - v;
    }

    const auto legCurrent = legConductance * (inverting - capacitorOffset);
    state.leg += 2.0 * legCurrent; // 2 * g * v - s with g * v = current + s
    state.feedback = 2.0 * feedbackCapacitor * v - state.feedback;
    state.diodeVoltage = v;
    return result;
}

void Chainsaw::buildCircuits(double rate) noexcept
{
    const auto resistance = distortionResistance(double(distortionValue.value()) * 0.1);
    describe(transistors, rate, resistance);
    clippingAmp.build(rate, resistance);
    describe(equaliser, rate, toneTaper(double(lowValue.value()) * 0.1), toneTaper(double(highValue.value()) * 0.1));
}

void Chainsaw::prepare(double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    oversampler.prepare(maxBlockSize);
    inputCapacitor.setCutoff(sampleRate, 3.4);  // 47 nF into 1 megohm
    outputCapacitor.setCutoff(sampleRate, 7.2); // 47 nF into 470 kilohms
    output.prepare(sampleRate, 0.02);
    describe(restingTransistors, 0, kDistortionPot);
    reset();
}

void Chainsaw::reset() noexcept
{
    oversampler.reset();
    inputCapacitor.reset();
    outputCapacitor.reset();
    distortionValue.invalidate();
    lowValue.invalidate();
    highValue.invalidate();
    output.restart();
    currentFactor = 0; // the next block starts from the operating point
}

float Chainsaw::processSample(ChannelState& state, float input) const noexcept
{
    transistors.process(state.transistors, {kBufferGain * double(input), kSupply});
    const auto amplified = clippingAmp.process(state.clippingAmp, state.transistors.output[0]);
    diodes.process(state.diodes, {amplified});

    // The op-amp sets its output so that both of its inputs are equal, if its supply allows
    std::array<double, 2> inputs{state.diodes.output[0], 0.0};
    inputs[1] = std::clamp(-equaliser.openOutput(0, state.equaliser, inputs) / equaliser.outputPerInput(0, 1), kLowestSwing,
                           kHighestSwing);
    equaliser.process(state.equaliser, inputs);
    return float(inputs[1]);
}

void Chainsaw::process(AudioBuffer& buffer) noexcept
{
    const auto factor = Oversampler::factorFor(oversampling.get(), 4, sampleRate);
    const auto rate = sampleRate * factor;

    auto moved = distortionValue.advance(distortion.get());
    // Each step rebuilds the circuit at once, so the steps have to be smaller than for filters that glide
    moved |= lowValue.advance(low.get(), 0.1f);
    moved |= highValue.advance(high.get(), 0.1f);
    if (moved || factor != currentFactor)
        buildCircuits(rate);
    if (factor != currentFactor)
    {
        currentFactor = factor;
        describe(diodes, rate);
        resting = {};
        resting.transistors = transistors.restingState(restingTransistors, {0.0, kSupply});
        const auto bias = resting.transistors.output[0];
        resting.clippingAmp = clippingAmp.restingState(bias);
        resting.diodes.capacitor[0] = 2.0 * 1e-6 * rate * bias;
        channels.fill(resting);
        channelsEqual = true;
    }

    output.setTarget(kOutputGain * audioTaper(level.get() * 0.1f));

    const auto numFrames = buffer.numFrames();
    if (channelsEqual && !std::equal(buffer.channel(0), buffer.channel(0) + numFrames, buffer.channel(1)))
    {
        channels[1] = channels[0];
        channelsEqual = false;
    }
    for (int channel = 0; channel < kNumChannels; ++channel)
        for (int i = 0; i < numFrames; ++i)
            buffer.channel(channel)[i] = inputCapacitor.highPass(channel, buffer.channel(channel)[i]);

    oversampler.process(buffer, factor,
                        [&](AudioBuffer& signal) noexcept
                        {
                            const auto processed = channelsEqual ? 1 : kNumChannels;
                            for (int channel = 0; channel < processed; ++channel)
                                for (int i = 0; i < signal.numFrames(); ++i)
                                    signal.channel(channel)[i] =
                                        processSample(channels[size_t(channel)], signal.channel(channel)[i]);
                            if (channelsEqual)
                                std::copy_n(signal.channel(0), signal.numFrames(), signal.channel(1));
                        });

    for (int i = 0; i < numFrames; ++i)
    {
        const auto volume = output.next();
        for (int channel = 0; channel < kNumChannels; ++channel)
        {
            auto& sample = buffer.channel(channel)[i];
            sample = volume * outputCapacitor.highPass(channel, sample);
        }
    }
}

void registerChainsaw(ModuleRegistry& registry)
{
    registry.add<Chainsaw>();
}

} // namespace gtr

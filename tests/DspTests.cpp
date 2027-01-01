#include "RealtimeGuard.h"
#include "TestHelpers.h"
#include "doctest.h"
#include "gtr/dsp/Oversampler.h"
#include "gtr/dsp/ToneStack.h"
#include "gtr/dsp/Tuner.h"

#include <algorithm>
#include <complex>
#include <map>

using namespace gtr;
using namespace test;

TEST_SUITE_BEGIN("dsp");

TEST_CASE("the oversampler is transparent and has the same latency for every factor")
{
    for (const auto factor : {1, 2, 4})
    {
        CAPTURE(factor);
        Oversampler oversampler;
        oversampler.prepare(64);
        const auto input = sine(5000, 0.5, 48000, 4800);
        auto left = input, right = input;
        for (int start = 0; start < 4800; start += 50) // not a power of two on purpose
        {
            AudioBuffer buffer(left.data() + start, right.data() + start, 50);
            oversampler.process(buffer, factor, [&](AudioBuffer& raised) { CHECK(raised.numFrames() == 50 * factor); });
        }
        float difference = 0;
        for (size_t i = 200; i < left.size(); ++i)
            difference = std::max(difference, std::abs(left[i] - input[i - size_t(Oversampler::kLatency)]));
        CHECK(difference < 2e-3f);
    }
}

TEST_CASE("oversampling suppresses aliasing")
{
    // The third harmonic of 15 kHz is 45 kHz, which folds back to 3 kHz at a sample rate of 48 kHz
    const auto alias = [](int factor)
    {
        Oversampler oversampler;
        oversampler.prepare(64);
        auto left = sine(15000, 1.0, 48000, 9600), right = left;
        for (int start = 0; start < 9600; start += 64)
        {
            AudioBuffer buffer(left.data() + start, right.data() + start, std::min(64, 9600 - start));
            oversampler.process(buffer, factor,
                                [](AudioBuffer& raised)
                                {
                                    for (int c = 0; c < 2; ++c)
                                        for (int i = 0; i < raised.numFrames(); ++i)
                                            raised.channel(c)[i] = std::tanh(3 * raised.channel(c)[i]);
                                });
        }
        return toDb(amplitudeAt(left, 3000, 48000, 1000));
    };
    CHECK(alias(1) > -20);
    CHECK(alias(2) < -55);
    CHECK(alias(4) < -55);
}

TEST_CASE("automatic oversampling reaches the same internal rate in every project")
{
    constexpr int automatic = 3;
    const auto parameter = Oversampler::parameter();
    CHECK(parameter.defaultValue == automatic);
    CHECK(parameter.choices[automatic] == "Auto");

    struct Expected
    {
        double sampleRate;
        int light, heavy; ///< For modules that need 2x and 4x at 48 kHz
    };
    for (const auto& [rate, light, heavy] :
         {Expected{44100, 2, 4}, Expected{48000, 2, 4}, Expected{88200, 1, 2}, Expected{96000, 1, 2}, Expected{176400, 1, 1},
          Expected{192000, 1, 1}, Expected{32000, 4, 4}, Expected{8000, 4, 4}})
    {
        CAPTURE(rate);
        CHECK(Oversampler::factorFor(automatic, 2, rate) == light);
        CHECK(Oversampler::factorFor(automatic, 4, rate) == heavy);
        for (int index = 0; index < automatic; ++index) // saved in presets and projects, so the meaning must not change
            CHECK(Oversampler::factorFor(index, 4, rate) == 1 << index);
    }
}

TEST_CASE("modules follow the sample rate when oversampling is automatic")
{
    IRLoader loader;
    int tested = 0;
    for (const auto& info : builtinRegistry().modules())
    {
        const auto render = [&](double rate, int index)
        {
            const auto module = builtinRegistry().create(info.typeId, {loader});
            module->parameters().find("oversampling")->setValue(index);
            module->prepare(rate, 64);
            return run(*module, sine(1000, 0.3, rate, 4800));
        };
        if (builtinRegistry().create(info.typeId, {loader})->parameters().find("oversampling") == nullptr)
            continue;
        CAPTURE(info.typeId);
        ++tested;
        const auto standard = render(48000, 3) == render(48000, 2) ? 2 : 1;
        CHECK(render(48000, 3) == render(48000, standard));
        CHECK(render(96000, 3) == render(96000, standard - 1));
        CHECK(render(192000, 3) == render(192000, 0));
    }
    CHECK(tested == 7);
}

namespace
{

/** Solves the tone stack as a network of resistors and capacitors, independently of the formula in ToneStack.cpp. */
double circuitGain(const ToneStackComponents& c, double frequency, double t, double m, double l)
{
    using Complex = std::complex<double>;
    enum
    {
        Top,
        Wiper,
        Bottom,
        Slope,
        Low,
        MidWiper,
        Count,
        Ground,
        Input
    };
    std::array<std::array<Complex, Count + 1>, Count> matrix{};
    const auto add = [&](int a, int b, Complex admittance)
    {
        matrix[size_t(a)][size_t(a)] += admittance;
        if (b < Count)
        {
            matrix[size_t(b)][size_t(b)] += admittance;
            matrix[size_t(a)][size_t(b)] -= admittance;
            matrix[size_t(b)][size_t(a)] -= admittance;
        }
        else if (b == Input)
            matrix[size_t(a)][Count] += admittance;
    };
    const Complex s(0, 2 * 3.14159265358979 * frequency);
    const auto resistor = [](double ohms) { return Complex(1 / (ohms + 1e-3)); };
    add(Top, Input, s * c.trebleCapacitor);
    add(Slope, Input, resistor(c.slopeResistor));
    add(Top, Wiper, resistor((1 - t) * c.trebleResistor));
    add(Wiper, Bottom, resistor(t * c.trebleResistor));
    add(Bottom, Slope, s * c.bassCapacitor);
    add(Bottom, Low, resistor(l * c.bassResistor));
    add(Slope, MidWiper, s * c.middleCapacitor);
    add(Low, MidWiper, resistor((1 - m) * c.middleResistor));
    add(MidWiper, Ground, resistor(m * c.middleResistor));

    for (size_t pivot = 0; pivot < Count; ++pivot)
        for (size_t row = 0; row < Count; ++row)
            if (row != pivot)
            {
                const auto factor = matrix[row][pivot] / matrix[pivot][pivot];
                for (size_t column = pivot; column <= Count; ++column)
                    matrix[row][column] -= factor * matrix[pivot][column];
            }
    return std::abs(matrix[Wiper][Count] / matrix[Wiper][Wiper]);
}

} // namespace

TEST_CASE("the tone stack behaves like its circuit")
{
    constexpr double rate = 192000;
    for (const auto& components : {ToneStackComponents::americanClean(), ToneStackComponents::modernHighGain()})
        for (const auto treble : {0.0, 0.5, 1.0})
            for (const auto middle : {0.0, 0.6, 1.0})
                for (const auto bass : {0.05, 0.9})
                    for (const auto frequency : {100.0, 800.0, 4000.0})
                    {
                        ToneStack stack(components);
                        stack.set(rate, treble, middle, bass);
                        auto signal = sine(frequency, 1, rate, 19200 * 2);
                        for (auto& sample : signal)
                            sample = stack.process(0, sample);
                        const auto expected = circuitGain(components, frequency, treble, middle, bass);
                        CAPTURE(treble);
                        CAPTURE(middle);
                        CAPTURE(bass);
                        CAPTURE(frequency);
                        CHECK(toDb(amplitudeAt(signal, frequency, rate, 19200)) == doctest::Approx(toDb(expected)).epsilon(0.02));
                    }
}

TEST_CASE("the tuner hears every string within two cents")
{
    for (const auto rate : {44100.0, 48000.0, 96000.0})
        for (const auto frequency : {30.87, 41.2, 82.41, 110.0, 146.83, 196.0, 246.94, 329.63, 440.0, 659.26})
        {
            Tuner tuner;
            tuner.prepare(rate, 64);
            tuner.parameters().find("enabled")->setValue(1);
            const auto detuned = frequency * std::pow(2.0, 7.0 / 1200);
            run(tuner, pluck(detuned, rate, int(rate * 0.6)));
            const auto reading = tuner.reading();
            CAPTURE(rate);
            CAPTURE(frequency);
            REQUIRE(reading.valid());
            CHECK(std::abs(1200 * std::log2(double(reading.frequency) / detuned)) < 2.0);
        }
}

TEST_CASE("the tuner names notes, ignores noise and mutes")
{
    Tuner tuner;
    tuner.prepare(48000, 64);
    auto& parameters = tuner.parameters();
    const auto input = sine(82.41, 0.3, 48000, 24000);
    CHECK(run(tuner, input) == input);
    CHECK(tuner.reading().noteName() == "-");

    parameters.find("enabled")->setValue(1);
    CHECK(peak(run(tuner, input), 2400) == 0);
    CHECK(tuner.reading().noteName() == "E2");
    CHECK(std::abs(tuner.reading().cents) < 1);

    parameters.find("mute")->setValue(0);
    CHECK(rms(run(tuner, input), 2400) == doctest::Approx(rms(input, 2400)));

    run(tuner, noise(0.2f, 24000));
    CHECK_FALSE(tuner.reading().valid());
}

TEST_CASE("every module stays stable with extreme and changing settings")
{
    IRLoader loader;
    for (const auto rate : {44100.0, 48000.0, 192000.0})
        for (const auto& info : builtinRegistry().modules())
        {
            CAPTURE(info.typeId);
            CAPTURE(rate);
            const auto module = builtinRegistry().create(info.typeId, {loader});
            module->prepare(rate, 64);
            const auto input = noise(1.0f, 6400);
            uint32_t random = 7;
            bool finite = true;
            float loudest = 0;
            for (int round = 0; round < 24; ++round)
            {
                for (const auto& parameter : module->parameters())
                {
                    random = random * 1664525u + 1013904223u;
                    const auto value = double(random >> 8) / double(1u << 24);
                    parameter->setNormalized(value < 0.25 ? 0 : value > 0.75 ? 1 : value);
                }
                for (const auto sample : run(*module, input))
                {
                    finite &= std::isfinite(sample);
                    loudest = std::max(loudest, std::abs(sample));
                }
            }
            CHECK(finite);
            CHECK(loudest < 300); // +50 dB: every EQ band and level at its maximum
        }
}

TEST_CASE("no module makes a sound without a signal, also right after it starts")
{
    IRLoader loader;
    for (const auto& info : builtinRegistry().modules())
    {
        CAPTURE(info.typeId);
        const auto module = builtinRegistry().create(info.typeId, {loader});
        module->prepare(48000, 64);
        CHECK(peak(run(*module, Signal(4800, 0.0f))) < 1e-6f);
    }
}

TEST_CASE("controls do not click when they jump")
{
    IRLoader loader;
    const auto input = sine(220, 0.05, 48000, 24000);
    const Signal before(input.begin(), input.begin() + 12000), after(input.begin() + 12000, input.end());
    for (const auto& info : builtinRegistry().modules())
    {
        const auto count = builtinRegistry().create(info.typeId, {loader})->parameters().size();
        for (int index = 0; index < count; ++index)
            for (const auto direction : {0, 1})
            {
                const auto module = builtinRegistry().create(info.typeId, {loader});
                auto& parameter = **(module->parameters().begin() + index);
                // The gate is meant to cut, and a new oversampling factor restarts the filters
                if (parameter.info().id == "oversampling" || info.typeId == "effect.noise_gate")
                    continue;
                CAPTURE(info.typeId);
                CAPTURE(parameter.info().id);
                CAPTURE(direction);
                module->prepare(48000, 64);
                parameter.setNormalized(direction);
                auto output = run(*module, before);
                parameter.setNormalized(1 - direction);
                const auto rest = run(*module, after);
                output.insert(output.end(), rest.begin(), rest.end());

                const auto loudest = peak(output, 2400);
                for (int pass = 0; pass < 3; ++pass)
                {
                    Biquad filter;
                    filter.set(BiquadCoefficients::highPass(48000, 7000));
                    for (auto& sample : output)
                        sample = filter.process(0, sample);
                }
                const auto usual = std::max(peak({output.begin(), output.begin() + 12000}, 2400), peak(output, 20000));
                // Distortion has its own treble, so only what stands out from it counts
                CHECK(peak(output, 2400) < std::max(2.5f * usual, 0.011f * loudest));
            }
    }
}

TEST_CASE("no module allocates or locks on the audio thread")
{
    IRLoader loader;
    for (const auto& info : builtinRegistry().modules())
    {
        CAPTURE(info.typeId);
        const auto module = builtinRegistry().create(info.typeId, {loader});
        module->prepare(48000, 64);
        AudioBufferStorage storage(64);
        auto buffer = storage.view(64);
        int violations = 0;
        for (const auto& parameter : module->parameters())
            for (const auto value : {0.0, 1.0, 0.5})
            {
                parameter->setNormalized(value);
                const RealtimeGuard guard;
                module->process(buffer);
                module->reset();
                module->process(buffer);
                violations += guard.violations();
            }
        CHECK(violations == 0);
    }
}

TEST_CASE("the distorting modules distort and the clean amp has headroom")
{
    IRLoader loader;
    const auto thirdHarmonic = [&](const char* type, const char* control, double value)
    {
        const auto module = builtinRegistry().create(type, {loader});
        module->parameters().find(control)->setValue(value);
        module->prepare(48000, 64);
        auto output = run(*module, sine(440, 0.1, 48000, 24000));
        if (const auto power = builtinRegistry().create(module->info().powerAmp, {loader}))
        {
            power->prepare(48000, 64);
            output = run(*power, output);
        }
        return toDb(amplitudeAt(output, 1320, 48000, 4800) / amplitudeAt(output, 440, 48000, 4800));
    };
    CHECK(thirdHarmonic("effect.overdrive", "drive", 8) > -25);
    CHECK(thirdHarmonic("effect.distortion", "gain", 6) > -20);
    CHECK(thirdHarmonic("preamp.modern_high_gain", "gain", 6) > -25);
    CHECK(thirdHarmonic("preamp.american_clean", "volume", 3) < -40);
    CHECK(thirdHarmonic("preamp.american_clean", "volume", 10) > -25);
}

TEST_CASE("chorus and flanger are transparent when dry, the flanger combs with either polarity")
{
    IRLoader loader;
    for (const auto* type : {"effect.chorus", "effect.flanger"})
    {
        const auto module = builtinRegistry().create(type, {loader});
        module->parameters().find("mix")->setValue(0);
        module->prepare(48000, 64);
        const auto input = noise(0.5f, 4800);
        CHECK(run(*module, input) == input);
    }

    const auto response = [&](double feedback, double frequency)
    {
        const auto flanger = builtinRegistry().create("effect.flanger", {loader});
        flanger->parameters().find("depth")->setValue(0); // the delay stands still at 0.25 ms
        flanger->parameters().find("feedback")->setValue(feedback);
        flanger->prepare(48000, 64);
        return amplitudeAt(run(*flanger, sine(frequency, 0.1, 48000, 9600)), frequency, 48000, 2400);
    };
    CHECK(response(80, 4000) > 2 * response(-80, 4000)); // one whole period fits into the delay
    CHECK(response(-80, 2000) > 0.0);
}

TEST_CASE("the noise gate opens at its threshold, holds, closes 6 dB lower and leaves the open signal alone")
{
    IRLoader loader;
    const auto gate = builtinRegistry().create("effect.noise_gate", {loader});
    gate->parameters().find("threshold")->setValue(-40);
    gate->parameters().find("release")->setValue(20);
    gate->prepare(48000, 64);
    const auto levelAfter = [&](double levelDb)
    {
        const auto input = sine(1000, std::pow(10.0, levelDb / 20), 48000, 24000);
        return toDb(rms(run(*gate, input), 12000) / rms(input, 12000));
    };
    CHECK(levelAfter(-41) < -90);
    CHECK(levelAfter(-39) == doctest::Approx(0).epsilon(0.001));
    CHECK(levelAfter(-45) == doctest::Approx(0).epsilon(0.001)); // still open
    CHECK(levelAfter(-47) < -90);
    CHECK(levelAfter(-41) < -90); // and now closed again
    CHECK(gate->status().find("Gate closed.  Guitar: -41 dB") == 0);

    gate->parameters().find("reduction")->setValue(20);
    CHECK(levelAfter(-60) == doctest::Approx(-20).epsilon(0.01));

    // The lowest notes cross zero slowly, but that is no reason to close, even with the shortest hold
    gate->parameters().find("hold")->setValue(15);
    const auto low = sine(41.2, 0.3, 48000, 48000);
    const auto output = run(*gate, low);
    CHECK(Signal(output.begin() + 4800, output.end()) == Signal(low.begin() + 4800, low.end()));
}

TEST_CASE("the noise gate closes as soon as the strings are damped, although other noise goes on")
{
    IRLoader loader;
    const auto gate = builtinRegistry().create("effect.noise_gate", {loader});
    gate->prepare(48000, 64);

    // A note that is damped after half a second. The hum behind it is above the level at which a fading note closes
    auto input = sine(300, 0.0025, 48000, 96000);
    const auto note = pluck(110, 48000, 24000);
    for (size_t i = 0; i < note.size(); ++i)
        input[i] += note[i];
    const auto output = run(*gate, input);
    CHECK(Signal(output.begin() + 4800, output.begin() + 24000) == Signal(input.begin() + 4800, input.begin() + 24000));
    CHECK(toDb(peak(Signal(output.begin() + 24000 + 3360, output.end()))) < -90); // 70 ms later and for the whole pause

    // A note that is left alone rings until it reaches the threshold
    gate->reset();
    const auto ringing = pluck(110, 48000, 72000);
    CHECK(Signal(run(*gate, ringing)).back() == ringing.back());
}

TEST_CASE("hysteresis and mute detection of the noise gate can be adjusted")
{
    IRLoader loader;
    const auto closesAt = [&](const std::map<std::string, double>& settings, double recentDb)
    {
        for (auto level = recentDb; level > -80; level -= 1)
        {
            const auto gate = builtinRegistry().create("effect.noise_gate", {loader});
            for (const auto& [id, value] : settings)
                gate->parameters().find(id)->setValue(value);
            gate->prepare(48000, 64);
            (void)run(*gate, sine(1000, std::pow(10.0, recentDb / 20), 48000, 9600));
            const auto rest = sine(1000, std::pow(10.0, level / 20), 48000, 4800);
            if (rms(run(*gate, rest), 4320) < 0.1 * rms(rest, 4320))
                return level;
        }
        return -1000.0;
    };
    CHECK(closesAt({{"mute_memory", 3000}}, -10) == doctest::Approx(-35).epsilon(0.03));
    CHECK(closesAt({{"mute_memory", 3000}, {"mute_drop", 12}}, -10) == doctest::Approx(-23).epsilon(0.05));
    CHECK(closesAt({{"mute_detection", 0}}, -10) == doctest::Approx(-56).epsilon(0.02)); // threshold -50, hysteresis 6
    CHECK(closesAt({{"mute_detection", 0}, {"hysteresis", 15}}, -10) == doctest::Approx(-65).epsilon(0.02));

    // No combination may keep a repeated note out
    const auto gate = builtinRegistry().create("effect.noise_gate", {loader});
    gate->parameters().find("hysteresis")->setValue(20);
    gate->parameters().find("mute_drop")->setValue(12);
    gate->parameters().find("mute_memory")->setValue(3000);
    gate->prepare(48000, 64);
    const auto note = sine(220, 0.2, 48000, 4800);
    (void)run(*gate, note);
    (void)run(*gate, Signal(9600, 0.0f));
    CHECK(rms(run(*gate, note), 2400) == doctest::Approx(rms(note, 2400)));
}

TEST_CASE("the noise gate opens within its attack time and can be adjusted while playing")
{
    IRLoader loader;
    const auto gate = builtinRegistry().create("effect.noise_gate", {loader});
    auto& parameters = gate->parameters();
    const Signal ones(9600, 0.5f);
    parameters.find("hold")->setValue(500); // the detector ignores a constant level after a moment
    for (const auto milliseconds : {0.1, 1.0, 20.0, 100.0})
    {
        CAPTURE(milliseconds);
        parameters.find("attack")->setValue(milliseconds);
        gate->prepare(48000, 64);
        const auto output = run(*gate, ones);
        const auto opened = std::find(output.begin(), output.end(), 0.5f) - output.begin();
        CHECK(double(opened) == doctest::Approx(48 * milliseconds).epsilon(0.02).scale(100));
    }

    // Turning the knobs under a ringing note is inaudible
    const auto note = sine(110, 0.5, 48000, 4800);
    (void)run(*gate, note);
    (void)run(*gate, note);
    for (const auto* id : {"attack", "hold", "release", "reduction", "threshold", "hysteresis", "mute_drop", "mute_memory"})
        for (const auto value : {0.0, 1.0, 0.5})
        {
            CAPTURE(id);
            parameters.find(id)->setNormalized(value);
            CHECK(run(*gate, note) == note);
        }

    // In a pause a new reduction is reached gradually
    parameters.find("threshold")->setValue(-20);
    parameters.find("attack")->setValue(1);
    const auto quiet = Signal(24000, 0.01f);
    (void)run(*gate, quiet);
    parameters.find("reduction")->setValue(6);
    const auto output = run(*gate, quiet);
    float largestStep = 0;
    for (size_t i = 1; i < output.size(); ++i)
        largestStep = std::max(largestStep, std::abs(output[i] - output[i - 1]));
    CHECK(output.back() == doctest::Approx(0.005f).epsilon(0.01));
    CHECK(largestStep < 0.01f / 40);
}

TEST_SUITE_END();

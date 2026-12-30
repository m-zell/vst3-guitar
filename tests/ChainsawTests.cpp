#include "TestHelpers.h"
#include "doctest.h"

#include <array>

using namespace gtr;
using namespace test;

TEST_SUITE_BEGIN("dsp");

namespace
{

Signal playChainsaw(const Signal& input, double distortion, double low, double high, double level = 10)
{
    IRLoader loader;
    const auto module = builtinRegistry().create("effect.chainsaw", {loader});
    module->parameters().find("distortion")->setValue(distortion);
    module->parameters().find("low")->setValue(low);
    module->parameters().find("high")->setValue(high);
    module->parameters().find("level")->setValue(level);
    module->prepare(48000, 64);
    return run(*module, input);
}

} // namespace

TEST_CASE("the chainsaw distorts like the simulation of its circuit")
{
    // Harmonics 1 to 8 in dB relative to 1 V, calculated by ngspice from tests/reference/chainsaw.cir
    struct Case
    {
        double distortion, low, high, frequency, amplitude;
        std::array<double, 8> harmonics;
    };
    const std::array cases{
        Case{10, 10, 10, 110, 0.2, {9.6, -11.4, -15.7, -8.4, -22.7, -6.4, -6.4, -9.2}},
        Case{10, 5, 5, 110, 0.2, {-4.2, -13.8, -18.8, -16.1, -36.7, -20.5, -24.0, -29.7}},
        Case{10, 2, 8, 220, 0.05, {-4.2, -11.6, -7.7, -10.7, -16.6, -12.7, -31.7, -15.6}},
        Case{0, 5, 5, 220, 0.2, {-5.6, -16.3, -22.2, -21.8, -54.7, -30.0, -37.5, -45.7}},
        Case{3, 10, 0, 440, 0.1, {-12.1, -35.7, -39.2, -32.4, -49.7, -29.9, -36.7, -32.8}},
    };
    for (const auto& c : cases)
    {
        const auto output = playChainsaw(sine(c.frequency, c.amplitude, 48000, 24000), c.distortion, c.low, c.high);
        for (size_t k = 0; k < c.harmonics.size(); ++k)
        {
            const auto measured = toDb(amplitudeAt(output, c.frequency * double(k + 1), 48000, 14400) / 0.3);
            CAPTURE(c.frequency);
            CAPTURE(k + 1);
            CHECK(std::abs(measured - c.harmonics[k]) < 0.5);
        }
    }
}

TEST_CASE("the chainsaw is silent without a signal, starts without a thump and keeps stereo apart")
{
    CHECK(peak(playChainsaw(Signal(4800, 0.0f), 10, 10, 10)) < 1e-4f);

    IRLoader loader;
    const auto module = builtinRegistry().create("effect.chainsaw", {loader});
    module->prepare(48000, 64);
    const auto input = pluck(110, 48000, 9600);
    const auto mono = run(*module, input);
    module->reset();
    auto left = input, right = Signal(input.size(), 0.0f);
    for (int start = 0; start < int(input.size()); start += 64)
    {
        AudioBuffer buffer(left.data() + start, right.data() + start, 64);
        module->process(buffer);
    }
    CHECK(left == mono);
    CHECK(peak(right) < 1e-4f);
}

TEST_CASE("the chainsaw keeps the level of a guitar at its default settings")
{
    const auto input = pluck(82.41, 48000, 48000);
    CHECK(std::abs(toDb(rms(playChainsaw(input, 10, 10, 10, 5)) / rms(input))) < 6);
}

TEST_SUITE_END();

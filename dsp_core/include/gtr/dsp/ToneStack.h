#pragma once

#include "gtr/core/AudioBuffer.h"

#include <array>

namespace gtr
{

/** Component values of the passive treble/middle/bass network used in most tube amplifiers, in ohms and farads. */
struct ToneStackComponents
{
    double trebleResistor, bassResistor, middleResistor, slopeResistor;
    double trebleCapacitor, bassCapacitor, middleCapacitor;

    static constexpr ToneStackComponents americanClean() { return {250e3, 250e3, 10e3, 100e3, 250e-12, 100e-9, 47e-9}; }
    static constexpr ToneStackComponents modernHighGain() { return {250e3, 1e6, 25e3, 47e3, 500e-12, 22e-9, 22e-9}; }
};

/**
    Exact digital version of that network, including the way its controls influence each other.

    The transfer function follows D. T. Yeh and J. O. Smith, "Discretization of the '59 Fender Bassman Tone Stack"
    (DAFx 2006), discretized with the bilinear transform.
*/
class ToneStack
{
public:
    explicit ToneStack(const ToneStackComponents& values) : components(values) {}

    /** Control positions from 0 to 1. */
    void set(double sampleRate, double treble, double middle, double bass) noexcept;
    void reset() noexcept { state = {}; }

    float process(int channel, float input) noexcept
    {
        auto& s = state[size_t(channel)];
        const double x = input;
        const auto y = b[0] * x + s[0];
        s[0] = b[1] * x - a[1] * y + s[1];
        s[1] = b[2] * x - a[2] * y + s[2];
        s[2] = b[3] * x - a[3] * y;
        return float(y);
    }

private:
    ToneStackComponents components;
    std::array<double, 4> a{1, 0, 0, 0}, b{1, 0, 0, 0};
    std::array<std::array<double, 3>, kNumChannels> state{};
};

} // namespace gtr

#pragma once

#include "gtr/dsp/Filters.h"

#include <array>

namespace gtr
{

/** Component values of the passive treble/middle/bass network used in most tube amplifiers, in ohms and farads. */
struct ToneStackComponents
{
    double trebleResistor;  ///< Treble potentiometer.
    double bassResistor;    ///< Bass potentiometer.
    double middleResistor;  ///< Middle potentiometer.
    double slopeResistor;   ///< Feeds the bass and middle part.
    double trebleCapacitor; ///< In front of the treble potentiometer.
    double bassCapacitor;   ///< In front of the bass potentiometer.
    double middleCapacitor; ///< In front of the middle potentiometer.

    /** Values of a clean American combo.
        @return Scooped middle, wide treble. */
    static constexpr ToneStackComponents americanClean() { return {250e3, 250e3, 10e3, 100e3, 250e-12, 100e-9, 47e-9}; }
    /** Values of a modern high-gain head.
        @return A less scooped middle. */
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
    /** Takes the values of a circuit.
        @param values For example ToneStackComponents::americanClean(). */
    explicit ToneStack(const ToneStackComponents& values) : components(values) {}

    /** Moves the controls. The first call after reset() applies at once, later ones glide.
        @param sampleRate In hertz.
        @param treble     Position from 0 to 1.
        @param middle     Position from 0 to 1.
        @param bass       Position from 0 to 1. */
    void set(double sampleRate, double treble, double middle, double bass) noexcept;
    /** Forgets all past audio. */
    void reset() noexcept
    {
        state = {};
        coefficients.restart();
    }

    /** Filters one sample.
        @param channel 0 is left, 1 is right.
        @param input   The sample.
        @return The filtered sample. */
    float process(int channel, float input) noexcept
    {
        const auto& [b0, b1, b2, b3, a1, a2, a3] = coefficients.next(channel);
        auto& s = state[size_t(channel)];
        const double x = input;
        const auto y = b0 * x + s[0];
        s[0] = b1 * x - a1 * y + s[1];
        s[1] = b2 * x - a2 * y + s[2];
        s[2] = b3 * x - a3 * y;
        return float(y);
    }

private:
    ToneStackComponents components;
    GlidingCoefficients<7> coefficients{{1, 0, 0, 0, 0, 0, 0}};
    std::array<std::array<double, 3>, kNumChannels> state{};
};

} // namespace gtr

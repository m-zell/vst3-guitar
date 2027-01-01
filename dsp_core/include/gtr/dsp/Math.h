#pragma once

#include <algorithm>
#include <cmath>

namespace gtr
{

inline constexpr double kPi = 3.14159265358979323846; ///< The ratio of circumference to diameter.

/** Converts a level.
    @param decibels 0 leaves the signal as it is.
    @return Factor for the samples. */
inline float decibelsToGain(float decibels) noexcept
{
    return std::pow(10.0f, decibels * 0.05f);
}

/** Like decibelsToGain(), but the lowest value of a level control means silence.
    @param decibels Value of the control.
    @param silence  The lowest value of the control.
    @return Factor for the samples. */
inline float levelToGain(float decibels, float silence) noexcept
{
    return decibels <= silence ? 0.0f : decibelsToGain(decibels);
}

/** Rational approximation of tanh with unity slope at zero that reaches +-1 smoothly at +-3.
    @param x Any value.
    @return From -1 to 1. */
inline float softClip(float x) noexcept
{
    x = std::clamp(x, -3.0f, 3.0f);
    const auto square = x * x;
    return x * (27.0f + square) / (27.0f + 9.0f * square);
}

/** Response of a potentiometer with audio taper, about 10 % in the middle.
    @param position From 0 to 1.
    @return From 0 to 1. */
inline float audioTaper(float position) noexcept
{
    return (std::pow(81.0f, position) - 1.0f) / 80.0f;
}

} // namespace gtr

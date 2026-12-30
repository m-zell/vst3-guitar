#include "gtr/dsp/Filters.h"

namespace gtr
{

namespace
{

struct Design
{
    double cosine, alpha;

    Design(double sampleRate, double frequency, double q) noexcept
    {
        const auto omega = 2.0 * kPi * std::clamp(frequency / sampleRate, 1e-5, 0.49);
        cosine = std::cos(omega);
        alpha = std::sin(omega) / (2.0 * q);
    }
};

BiquadCoefficients normalize(double b0, double b1, double b2, double a0, double a1, double a2) noexcept
{
    return {b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
}

} // namespace

BiquadCoefficients BiquadCoefficients::lowPass(double sampleRate, double frequency, double q) noexcept
{
    const Design d(sampleRate, frequency, q);
    const auto b = 1 - d.cosine;
    return normalize(b / 2, b, b / 2, 1 + d.alpha, -2 * d.cosine, 1 - d.alpha);
}

BiquadCoefficients BiquadCoefficients::highPass(double sampleRate, double frequency, double q) noexcept
{
    const Design d(sampleRate, frequency, q);
    const auto b = 1 + d.cosine;
    return normalize(b / 2, -b, b / 2, 1 + d.alpha, -2 * d.cosine, 1 - d.alpha);
}

BiquadCoefficients BiquadCoefficients::peak(double sampleRate, double frequency, double q, double gainDb) noexcept
{
    const Design d(sampleRate, frequency, q);
    const auto a = std::pow(10.0, gainDb / 40);
    return normalize(1 + d.alpha * a, -2 * d.cosine, 1 - d.alpha * a, 1 + d.alpha / a, -2 * d.cosine, 1 - d.alpha / a);
}

BiquadCoefficients BiquadCoefficients::lowShelf(double sampleRate, double frequency, double gainDb) noexcept
{
    const Design d(sampleRate, frequency, 0.7071);
    const auto a = std::pow(10.0, gainDb / 40), k = 2 * std::sqrt(a) * d.alpha, w = d.cosine;
    return normalize(a * ((a + 1) - (a - 1) * w + k), 2 * a * ((a - 1) - (a + 1) * w), a * ((a + 1) - (a - 1) * w - k),
                     (a + 1) + (a - 1) * w + k, -2 * ((a - 1) + (a + 1) * w), (a + 1) + (a - 1) * w - k);
}

BiquadCoefficients BiquadCoefficients::highShelf(double sampleRate, double frequency, double gainDb) noexcept
{
    const Design d(sampleRate, frequency, 0.7071);
    const auto a = std::pow(10.0, gainDb / 40), k = 2 * std::sqrt(a) * d.alpha, w = d.cosine;
    return normalize(a * ((a + 1) + (a - 1) * w + k), -2 * a * ((a - 1) + (a + 1) * w), a * ((a + 1) + (a - 1) * w - k),
                     (a + 1) - (a - 1) * w + k, 2 * ((a - 1) - (a + 1) * w), (a + 1) - (a - 1) * w - k);
}

} // namespace gtr

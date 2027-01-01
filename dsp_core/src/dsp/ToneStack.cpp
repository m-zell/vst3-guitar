#include "gtr/dsp/ToneStack.h"

namespace gtr
{

void ToneStack::set(double sampleRate, double t, double m, double l) noexcept
{
    const auto R1 = components.trebleResistor, R2 = components.bassResistor, R3 = components.middleResistor,
               R4 = components.slopeResistor;
    const auto C1 = components.trebleCapacitor, C2 = components.bassCapacitor, C3 = components.middleCapacitor;
    const auto C12 = C1 * C2, C13 = C1 * C3, C23 = C2 * C3, C123 = C1 * C2 * C3;

    // H(s) = (b1 s + b2 s^2 + b3 s^3) / (1 + a1 s + a2 s^2 + a3 s^3), the names match the paper
    const auto b1 = t * C1 * R1 + m * C3 * R3 + l * (C1 * R2 + C2 * R2) + (C1 * R3 + C2 * R3);
    const auto b2 = t * (C12 * R1 * R4 + C13 * R1 * R4) - m * m * (C13 * R3 * R3 + C23 * R3 * R3) +
                    m * (C13 * R1 * R3 + C13 * R3 * R3 + C23 * R3 * R3) + l * (C12 * R1 * R2 + C12 * R2 * R4 + C13 * R2 * R4) +
                    l * m * (C13 * R2 * R3 + C23 * R2 * R3) + (C12 * R1 * R3 + C12 * R3 * R4 + C13 * R3 * R4);
    const auto b3 = l * m * (C123 * R1 * R2 * R3 + C123 * R2 * R3 * R4) - m * m * (C123 * R1 * R3 * R3 + C123 * R3 * R3 * R4) +
                    m * (C123 * R1 * R3 * R3 + C123 * R3 * R3 * R4) + t * C123 * R1 * R3 * R4 - t * m * C123 * R1 * R3 * R4 +
                    t * l * C123 * R1 * R2 * R4;
    const auto a1 = (C1 * R1 + C1 * R3 + C2 * R3 + C2 * R4 + C3 * R4) + m * C3 * R3 + l * (C1 * R2 + C2 * R2);
    const auto a2 = m * (C13 * R1 * R3 - C23 * R3 * R4 + C13 * R3 * R3 + C23 * R3 * R3) +
                    l * m * (C13 * R2 * R3 + C23 * R2 * R3) - m * m * (C13 * R3 * R3 + C23 * R3 * R3) +
                    l * (C12 * R2 * R4 + C12 * R1 * R2 + C13 * R2 * R4 + C23 * R2 * R4) +
                    (C12 * R1 * R4 + C13 * R1 * R4 + C12 * R3 * R4 + C12 * R1 * R3 + C13 * R3 * R4 + C23 * R3 * R4);
    const auto a3 = l * m * (C123 * R1 * R2 * R3 + C123 * R2 * R3 * R4) - m * m * (C123 * R1 * R3 * R3 + C123 * R3 * R3 * R4) +
                    m * (C123 * R3 * R3 * R4 + C123 * R1 * R3 * R3 - C123 * R1 * R3 * R4) + l * C123 * R1 * R2 * R4 +
                    C123 * R1 * R3 * R4;

    const auto c = 2 * sampleRate, c2 = c * c, c3 = c2 * c;
    const auto a0 = 1 + a1 * c + a2 * c2 + a3 * c3;
    coefficients.set({(b1 * c + b2 * c2 + b3 * c3) / a0, (b1 * c - b2 * c2 - 3 * b3 * c3) / a0,
                      (-b1 * c - b2 * c2 + 3 * b3 * c3) / a0, (-b1 * c + b2 * c2 - b3 * c3) / a0,
                      (3 + a1 * c - a2 * c2 - 3 * a3 * c3) / a0, (3 - a1 * c - a2 * c2 + 3 * a3 * c3) / a0,
                      (1 - a1 * c + a2 * c2 - a3 * c3) / a0});
}

} // namespace gtr

#include "gtr/ir/Fft.h"

#include "gtr/dsp/Math.h"

#include <cassert>
#include <utility>

namespace gtr
{

Fft::Fft(int size) : length(size), reversed(size_t(size)), cosines(size_t(size) / 2), sines(size_t(size) / 2)
{
    assert(size >= 2 && (size & (size - 1)) == 0);
    for (int i = 1, j = 0; i < size; ++i)
    {
        auto bit = size / 2;
        for (; j & bit; bit /= 2)
            j ^= bit;
        j ^= bit;
        reversed[size_t(i)] = j;
    }
    for (int i = 0; i < size / 2; ++i)
    {
        cosines[size_t(i)] = float(std::cos(2 * kPi * i / size));
        sines[size_t(i)] = float(std::sin(2 * kPi * i / size));
    }
}

void Fft::forward(float* real, float* imaginary) const noexcept
{
    for (int i = 0; i < length; ++i)
        if (const auto j = reversed[size_t(i)]; i < j)
        {
            std::swap(real[i], real[j]);
            std::swap(imaginary[i], imaginary[j]);
        }

    for (int half = 1; half < length; half *= 2)
    {
        const auto stride = length / (2 * half);
        for (int start = 0; start < length; start += 2 * half)
            for (int k = 0; k < half; ++k)
            {
                const auto c = cosines[size_t(k * stride)], s = sines[size_t(k * stride)];
                const auto a = start + k, b = a + half;
                const auto re = real[b] * c + imaginary[b] * s;
                const auto im = imaginary[b] * c - real[b] * s;
                real[b] = real[a] - re;
                imaginary[b] = imaginary[a] - im;
                real[a] += re;
                imaginary[a] += im;
            }
    }
}

void Fft::inverse(float* real, float* imaginary) const noexcept
{
    forward(imaginary, real); // swapping the parts turns the forward transform into the inverse one
    const auto scale = 1.0f / float(length);
    for (int i = 0; i < length; ++i)
    {
        real[i] *= scale;
        imaginary[i] *= scale;
    }
}

} // namespace gtr

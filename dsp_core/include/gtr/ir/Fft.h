#pragma once

#include <vector>

namespace gtr
{

/** Complex radix-2 FFT on separate real and imaginary arrays. Tables are built once, transforms never allocate. */
class Fft
{
public:
    explicit Fft(int size); ///< Must be a power of two.

    [[nodiscard]] int size() const noexcept { return length; }
    void forward(float* real, float* imaginary) const noexcept;
    /** Includes the scaling by 1 / size. */
    void inverse(float* real, float* imaginary) const noexcept;

private:
    int length;
    std::vector<int> reversed;
    std::vector<float> cosines, sines;
};

} // namespace gtr

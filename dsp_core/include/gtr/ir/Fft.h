#pragma once

#include <vector>

namespace gtr
{

/** Complex radix-2 FFT on separate real and imaginary arrays. Tables are built once, transforms never allocate. */
class Fft
{
public:
    /** Builds the tables.
        @param size Number of complex values. Must be a power of two. */
    explicit Fft(int size);

    /** The length of every transform.
        @return Number of complex values. */
    [[nodiscard]] int size() const noexcept { return length; }
    /** Transforms from time to frequency in place.
        @param real      size() values.
        @param imaginary size() values. */
    void forward(float* real, float* imaginary) const noexcept;
    /** Transforms from frequency to time in place. Includes the scaling by 1 / size.
        @param real      size() values.
        @param imaginary size() values. */
    void inverse(float* real, float* imaginary) const noexcept;

private:
    int length;
    std::vector<int> reversed;
    std::vector<float> cosines, sines;
};

} // namespace gtr

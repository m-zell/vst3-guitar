#include "gtr/dsp/Oversampler.h"

#include "gtr/dsp/Math.h"

namespace gtr
{

namespace
{

double besselI0(double x) noexcept
{
    double sum = 1, term = 1;
    for (int k = 1; k < 40; ++k)
    {
        term *= (x / (2 * k)) * (x / (2 * k));
        sum += term;
    }
    return sum;
}

} // namespace

// The impulse response has zeros at every odd index except for the center, which is 0.5. The even branch therefore
// needs all the multiplications and the odd branch is a delay. Each conversion delays by kCenter samples at the higher
// rate, up and down together by kCenter samples at the lower rate.
template <int NumTaps>
Oversampler::HalfBand<NumTaps>::HalfBand(double kaiserBeta)
{
    double sum = 0;
    std::array<double, size_t(kBranch)> exact{};
    for (int j = 0; j < kBranch; ++j)
    {
        const double offset = 2 * j - kCenter;
        const auto ratio = offset / (kCenter + 1);
        const auto window = besselI0(kaiserBeta * std::sqrt(1 - ratio * ratio)) / besselI0(kaiserBeta);
        exact[size_t(j)] = window * std::sin(kPi * offset / 2) / (kPi * offset);
        sum += exact[size_t(j)];
    }
    for (size_t j = 0; j < taps.size(); ++j)
        taps[j] = float(exact[j] * 0.5 / sum); // both branches pass DC with the same gain
}

template <int NumTaps>
void Oversampler::HalfBand<NumTaps>::prepare(int maxInputFrames)
{
    for (auto* histories : {&upHistory, &evenHistory, &oddHistory})
        for (auto& history : *histories)
            history.assign(size_t(kBranch + maxInputFrames), 0.0f);
}

template <int NumTaps>
void Oversampler::HalfBand<NumTaps>::reset() noexcept
{
    for (auto* histories : {&upHistory, &evenHistory, &oddHistory})
        for (auto& history : *histories)
            std::fill(history.begin(), history.end(), 0.0f);
}

// Every history starts with the last kBranch values of the previous block, followed by the new ones. The taps are
// symmetric, so the convolution can run forwards.
template <int NumTaps>
void Oversampler::HalfBand<NumTaps>::up(const AudioBuffer& input, const AudioBuffer& output) noexcept
{
    const auto frames = input.numFrames();
    for (int channel = 0; channel < kNumChannels; ++channel)
    {
        auto* history = upHistory[size_t(channel)].data();
        std::copy_n(input.channel(channel), frames, history + kBranch);
        auto* out = output.channel(channel);
        for (int i = 0; i < frames; ++i)
        {
            const auto* oldest = history + i + 1;
            float sum = 0;
            for (int j = 0; j < kBranch; ++j)
                sum += taps[size_t(j)] * oldest[j];
            out[2 * i] = 2.0f * sum;
            out[2 * i + 1] = history[kBranch + i - (kCenter - 1) / 2];
        }
        std::copy_n(history + frames, kBranch, history);
    }
}

template <int NumTaps>
void Oversampler::HalfBand<NumTaps>::down(const AudioBuffer& input, const AudioBuffer& output) noexcept
{
    const auto frames = output.numFrames();
    for (int channel = 0; channel < kNumChannels; ++channel)
    {
        auto* even = evenHistory[size_t(channel)].data();
        auto* odd = oddHistory[size_t(channel)].data();
        const auto* in = input.channel(channel);
        for (int i = 0; i < frames; ++i)
        {
            even[kBranch + i] = in[2 * i];
            odd[kBranch + i] = in[2 * i + 1];
        }
        auto* out = output.channel(channel);
        for (int i = 0; i < frames; ++i)
        {
            const auto* oldest = even + i + 1;
            float sum = 0;
            for (int j = 0; j < kBranch; ++j)
                sum += taps[size_t(j)] * oldest[j];
            out[i] = sum + 0.5f * odd[kBranch + i - (kCenter + 1) / 2];
        }
        std::copy_n(even + frames, kBranch, even);
        std::copy_n(odd + frames, kBranch, odd);
    }
}

ParameterInfo Oversampler::parameter()
{
    return ParameterInfo::choice("oversampling", "Oversampling", {"1x", "2x", "4x", "Auto"}, 3);
}

int Oversampler::factorFor(int index, int standardFactor, double sampleRate) noexcept
{
    if (index < 3)
        return 1 << index;
    int factor = 1;
    while (factor < kMaxFactor && sampleRate * factor < 44100.0 * standardFactor)
        factor *= 2;
    return factor;
}

Oversampler::Oversampler() : outer(7.0), inner(5.5) {}

void Oversampler::prepare(int maxBlockSize)
{
    outer.prepare(maxBlockSize);
    inner.prepare(maxBlockSize * 2);
    doubled.resize(maxBlockSize * 2);
    quadrupled.resize(maxBlockSize * 4);

    // The inner filter pair delays by 7 samples at 2x. One more makes it 4 whole samples at 1x.
    constexpr int outerLatency = 23, innerLatency = 7;
    static_assert(outerLatency + (innerLatency + 1) / 2 == kLatency);
    alignment4x.prepare(1);
    padding2x.prepare((innerLatency + 1) / 2);
    padding1x.prepare(kLatency);
}

void Oversampler::reset() noexcept
{
    outer.reset();
    inner.reset();
    padding1x.reset();
    padding2x.reset();
    alignment4x.reset();
}

AudioBuffer Oversampler::upsample(const AudioBuffer& buffer) noexcept
{
    if (currentFactor == 1)
        return buffer;
    const auto twice = doubled.view(buffer.numFrames() * 2);
    outer.up(buffer, twice);
    if (currentFactor == 2)
        return twice;
    const auto fourTimes = quadrupled.view(buffer.numFrames() * 4);
    inner.up(twice, fourTimes);
    return fourTimes;
}

void Oversampler::downsample(const AudioBuffer& raised, const AudioBuffer& buffer) noexcept
{
    if (currentFactor == 1)
        return padding1x.process(buffer, buffer);
    if (currentFactor == 2)
    {
        outer.down(raised, buffer);
        return padding2x.process(buffer, buffer);
    }
    const auto twice = doubled.view(buffer.numFrames() * 2);
    inner.down(raised, twice);
    alignment4x.process(twice, twice);
    outer.down(twice, buffer);
}

} // namespace gtr

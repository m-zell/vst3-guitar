#include "gtr/ir/PartitionedConvolver.h"

#include <algorithm>

namespace gtr
{

namespace
{

float dot(const float* a, const float* b) noexcept
{
    // Independent lanes let the compiler use vector instructions without relaxing the floating point rules
    constexpr int lanes = 8;
    float sums[lanes] = {};
    for (int i = 0; i < PreparedIr::kPartitionSize; i += lanes)
        for (int lane = 0; lane < lanes; ++lane)
            sums[lane] += a[i + lane] * b[i + lane];
    return (sums[0] + sums[1] + sums[2] + sums[3]) + (sums[4] + sums[5] + sums[6] + sums[7]);
}

} // namespace

PreparedIr::PreparedIr(const std::vector<float>& samples) : numSamples(int(samples.size())), head(size_t(kPartitionSize), 0.0f)
{
    for (int i = 0; i < std::min(kPartitionSize, numSamples); ++i)
        head[size_t(kPartitionSize - 1 - i)] = samples[size_t(i)];

    partitions = std::max(0, (numSamples - 1) / kPartitionSize);
    real.assign(size_t(partitions * kFftSize), 0.0f);
    imaginary.assign(size_t(partitions * kFftSize), 0.0f);
    const Fft fft(kFftSize);
    for (int p = 0; p < partitions; ++p)
    {
        const auto start = (p + 1) * kPartitionSize;
        std::copy_n(samples.begin() + start, std::min(kPartitionSize, numSamples - start), real.begin() + p * kFftSize);
        fft.forward(real.data() + p * kFftSize, imaginary.data() + p * kFftSize);
    }
}

void PartitionedConvolver::prepare(double sampleRate, int maxLength)
{
    maxPartitions = std::max(1, (maxLength - 1) / kPartition);
    spectraReal.assign(size_t(maxPartitions * kFftSize), 0.0f);
    spectraImaginary.assign(size_t(maxPartitions * kFftSize), 0.0f);
    for (auto* buffer : {&inputLeft, &inputRight, &workReal, &workImaginary})
        buffer->assign(size_t(kFftSize), 0.0f);
    for (auto* voice : {&current, &previous})
    {
        voice->impulseResponse = nullptr;
        voice->left.assign(size_t(kPartition), 0.0f);
        voice->right.assign(size_t(kPartition), 0.0f);
    }
    fadeLength = std::max(1, int(0.02 * sampleRate) / kPartition) * kPartition;
    reset();
}

void PartitionedConvolver::reset() noexcept
{
    for (auto* buffer : {&spectraReal, &spectraImaginary, &inputLeft, &inputRight, &current.left, &current.right})
        std::fill(buffer->begin(), buffer->end(), 0.0f);
    newestSpectrum = position = fadeRemaining = 0;
    previous.impulseResponse = nullptr;
    current.impulseResponse = target; // nothing is sounding, so no crossfade is needed
}

bool PartitionedConvolver::isUsing(const PreparedIr* impulseResponse) const noexcept
{
    return impulseResponse == target || impulseResponse == current.impulseResponse || impulseResponse == previous.impulseResponse;
}

void PartitionedConvolver::process(AudioBuffer& buffer) noexcept
{
    for (int start = 0; start < buffer.numFrames();)
    {
        const auto frames = std::min(kPartition - position, buffer.numFrames() - start);
        auto* left = buffer.channel(0) + start;
        auto* right = buffer.channel(1) + start;
        std::copy_n(left, frames, inputLeft.data() + kPartition + position);
        std::copy_n(right, frames, inputRight.data() + kPartition + position);

        const auto render = [&](const Voice& voice, int i, float& outLeft, float& outRight)
        {
            outLeft = outRight = 0.0f;
            if (voice.impulseResponse == nullptr)
                return;
            const auto* head = voice.impulseResponse->head.data();
            const auto at = position + i;
            outLeft = voice.left[size_t(at)] + dot(head, inputLeft.data() + at + 1);
            outRight = voice.right[size_t(at)] + dot(head, inputRight.data() + at + 1);
        };

        for (int i = 0; i < frames; ++i)
        {
            render(current, i, left[i], right[i]);
            if (fadeRemaining > 0)
            {
                float oldLeft, oldRight;
                render(previous, i, oldLeft, oldRight);
                const auto old = float(fadeRemaining--) / float(fadeLength);
                left[i] += old * (oldLeft - left[i]);
                right[i] += old * (oldRight - right[i]);
            }
        }

        start += frames;
        position += frames;
        if (position == kPartition)
            finishPartition();
    }
}

void PartitionedConvolver::finishPartition() noexcept
{
    position = 0;
    newestSpectrum = (newestSpectrum + maxPartitions - 1) % maxPartitions;
    auto* real = spectraReal.data() + newestSpectrum * kFftSize;
    auto* imaginary = spectraImaginary.data() + newestSpectrum * kFftSize;
    std::copy_n(inputLeft.data(), kFftSize, real);
    std::copy_n(inputRight.data(), kFftSize, imaginary);
    fft.forward(real, imaginary);
    std::copy_n(inputLeft.data() + kPartition, kPartition, inputLeft.data());
    std::copy_n(inputRight.data() + kPartition, kPartition, inputRight.data());

    updateVoices();
    renderTail(current);
    if (fadeRemaining > 0)
        renderTail(previous);
}

void PartitionedConvolver::updateVoices() noexcept
{
    if (fadeRemaining > 0)
        return;
    previous.impulseResponse = nullptr;
    if (target != current.impulseResponse)
    {
        previous.impulseResponse = current.impulseResponse;
        current.impulseResponse = target;
        fadeRemaining = fadeLength;
    }
}

void PartitionedConvolver::renderTail(Voice& voice) noexcept
{
    if (voice.impulseResponse == nullptr)
        return;
    std::fill(workReal.begin(), workReal.end(), 0.0f);
    std::fill(workImaginary.begin(), workImaginary.end(), 0.0f);
    auto* sumReal = workReal.data();
    auto* sumImaginary = workImaginary.data();

    const auto count = std::min(voice.impulseResponse->numPartitions(), maxPartitions);
    for (int p = 0; p < count; ++p)
    {
        const auto slot = ((newestSpectrum + p) % maxPartitions) * kFftSize;
        const auto* xr = spectraReal.data() + slot;
        const auto* xi = spectraImaginary.data() + slot;
        const auto* hr = voice.impulseResponse->real.data() + p * kFftSize;
        const auto* hi = voice.impulseResponse->imaginary.data() + p * kFftSize;
        for (int k = 0; k < kFftSize; ++k)
        {
            sumReal[k] += xr[k] * hr[k] - xi[k] * hi[k];
            sumImaginary[k] += xr[k] * hi[k] + xi[k] * hr[k];
        }
    }

    fft.inverse(sumReal, sumImaginary);
    std::copy_n(sumReal + kPartition, kPartition, voice.left.data());
    std::copy_n(sumImaginary + kPartition, kPartition, voice.right.data());
}

} // namespace gtr

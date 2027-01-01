#pragma once

#include "gtr/core/AudioBuffer.h"
#include "gtr/ir/Fft.h"

#include <memory>
#include <vector>

namespace gtr
{

/** An impulse response, cut into partitions and transformed. Immutable, so that threads can share it. */
class PreparedIr
{
public:
    /** Cuts and transforms. Allocates, so never call it on the audio thread.
        @param samples Must have the sample rate at which the convolver runs. */
    explicit PreparedIr(const std::vector<float>& samples);

    static constexpr int kPartitionSize = 64;           ///< Samples per partition.
    static constexpr int kFftSize = 2 * kPartitionSize; ///< Length of the transforms.

    /** The length of the impulse response.
        @return Samples. */
    [[nodiscard]] int length() const noexcept { return numSamples; }
    /** The effort of the convolution.
        @return Transformed partitions, without the first one. */
    [[nodiscard]] int numPartitions() const noexcept { return partitions; }

private:
    friend class PartitionedConvolver;

    int numSamples = 0;
    int partitions = 0;                 ///< Transformed partitions, without the head.
    std::vector<float> head;            ///< The first partition in reversed order, applied in the time domain.
    std::vector<float> real, imaginary; ///< kFftSize values per partition.
};

/**
    Uniformly partitioned overlap-save convolution without latency.

    The first partition runs in the time domain, the rest in the frequency domain. Blocks may have any size. Left and
    right travel through one complex transform as its real and imaginary part, which is exact because the impulse
    response is real and the same for both.

    The convolver does not own impulse responses. After setTarget() it crossfades to the new one and keeps reading the
    old one until isUsing() returns false for it.
*/
class PartitionedConvolver
{
public:
    /** Allocates room for impulse responses.
        @param sampleRate In hertz.
        @param maxLength  In samples. Longer ones are cut off. */
    void prepare(double sampleRate, int maxLength);
    /** Forgets all past audio and ends a crossfade. */
    void reset() noexcept;

    /** Chooses the impulse response. Takes effect at the next partition, or after a crossfade that is still running.
        @param impulseResponse Must exist until isUsing() returns false for it. nullptr means silence. */
    void setTarget(const PreparedIr* impulseResponse) noexcept { target = impulseResponse; }
    /** Whether an impulse response is still read.
        @param impulseResponse Any address.
        @return True if it is the target, plays now or fades out. */
    [[nodiscard]] bool isUsing(const PreparedIr* impulseResponse) const noexcept;

    /** Convolves one block of any size.
        @param buffer Changes in place. */
    void process(AudioBuffer& buffer) noexcept;

private:
    static constexpr int kPartition = PreparedIr::kPartitionSize;
    static constexpr int kFftSize = PreparedIr::kFftSize;

    struct Voice
    {
        const PreparedIr* impulseResponse = nullptr;
        std::vector<float> left, right; ///< Contribution of all transformed partitions to the current block.
    };

    void finishPartition() noexcept;
    void renderTail(Voice& voice) noexcept;
    void updateVoices() noexcept;

    Fft fft{kFftSize};
    const PreparedIr* target = nullptr;
    Voice current, previous;
    std::vector<float> inputLeft, inputRight; ///< The previous and the current block of input.
    std::vector<float> spectraReal, spectraImaginary;
    std::vector<float> workReal, workImaginary;
    int maxPartitions = 0, newestSpectrum = 0, position = 0;
    int fadeLength = 1, fadeRemaining = 0;
};

} // namespace gtr

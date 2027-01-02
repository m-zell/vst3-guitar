#pragma once

#include "gtr/core/AudioBuffer.h"
#include "gtr/core/Parameter.h"
#include "gtr/dsp/DelayLine.h"

#include <array>
#include <vector>

namespace gtr
{

/**
    Runs a nonlinear stage at 1x, 2x or 4x the sample rate to push aliasing out of the audible range.

    Linear-phase half-band filters with polyphase branches do the conversion. The latency is the same for every
    factor, so the factor can change while playing without disturbing the latency compensation of the graph.
*/
class Oversampler
{
public:
    static constexpr int kMaxFactor = 4; ///< Highest multiple of the sample rate.
    static constexpr int kLatency =
        27; ///< Delay in samples, the same for every factor. Return it from IAudioModule::latencySamples().

    /** The parameter that every module with an oversampler should offer. Index 0, 1, 2 stands for 1x, 2x, 4x and 3 for Auto,
        the default. Auto comes last because presets and projects store the index.
        @return The description for ModuleBase::add(). */
    static ParameterInfo parameter();

    /** The factor for a value of parameter(). Auto takes the smallest factor that reaches the same internal rate, so a
        project at 96 kHz gets by with half of it.
        @param index          Value of the parameter.
        @param standardFactor What the module needs at 44.1 and 48 kHz.
        @param sampleRate     In hertz.
        @return 1, 2 or 4 for process(). */
    static int factorFor(int index, int standardFactor, double sampleRate) noexcept;

    Oversampler();
    /** Allocates the buffers.
        @param maxBlockSize The longest block that will come. */
    void prepare(int maxBlockSize);
    /** Forgets all past audio. */
    void reset() noexcept;

    /** Runs a stage at a higher sample rate.
        @tparam Stage Callable with an AudioBuffer&.
        @param buffer Changes in place.
        @param factor From factorFor(). Another one than before restarts the filters.
        @param stage  Receives the signal at `factor` times the sample rate and with `factor` times the frames. */
    template <typename Stage>
    void process(AudioBuffer& buffer, int factor, Stage&& stage) noexcept
    {
        if (factor != currentFactor)
        {
            reset();
            currentFactor = factor;
        }
        auto raised = upsample(buffer);
        stage(raised);
        downsample(raised, buffer);
    }

private:
    template <int NumTaps>
    class HalfBand
    {
    public:
        static constexpr int kCenter = (NumTaps - 1) / 2;
        static constexpr int kBranch = (NumTaps + 1) / 2; ///< Taps of the branch that is not a pure delay.
        static_assert(NumTaps % 4 == 3);

        explicit HalfBand(double kaiserBeta);
        void prepare(int maxInputFrames);
        void reset() noexcept;
        void up(const AudioBuffer& input, const AudioBuffer& output) noexcept;
        void down(const AudioBuffer& input, const AudioBuffer& output) noexcept;

    private:
        std::array<float, size_t(kBranch)> taps{};
        std::array<std::vector<float>, kNumChannels> upHistory, evenHistory, oddHistory;
    };

    AudioBuffer upsample(const AudioBuffer& buffer) noexcept;
    void downsample(const AudioBuffer& raised, const AudioBuffer& buffer) noexcept;

    HalfBand<47> outer;
    HalfBand<15> inner;
    FixedDelay padding1x, padding2x, alignment4x;
    AudioBufferStorage doubled, quadrupled;
    int currentFactor = 1;
};

} // namespace gtr

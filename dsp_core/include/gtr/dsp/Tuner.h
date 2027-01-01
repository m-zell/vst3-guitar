#pragma once

#include "gtr/core/IAudioModule.h"
#include "gtr/dsp/Filters.h"
#include "gtr/dsp/Smoothing.h"

#include <array>
#include <atomic>
#include <vector>

namespace gtr
{

/**
    Chromatic tuner for the input stage. The engine runs it in front of the graph, so it always hears the clean signal.

    The pitch comes from a normalized autocorrelation at a reduced sample rate. Every incoming sample adds its share to
    all lags, so the load is constant and nothing has to run on another thread.
*/
class Tuner final : public ModuleBase
{
public:
    /** The result of a measurement. */
    struct Reading
    {
        float frequency = 0; ///< 0 means that no clear pitch was found.
        int midiNote = 0;    ///< 69 is the A above middle C.
        float cents = 0;     ///< Deviation from that note, -50 to 50.

        /** Whether there is a clear pitch.
            @return False for silence and for sounds without a pitch. */
        [[nodiscard]] bool valid() const noexcept { return frequency > 0; }
        /** The note as text.
            @return For example "E2", or "-" without a pitch. */
        [[nodiscard]] std::string noteName() const; ///< For example "E2", or "-" without a pitch.
    };

    /** Describes the tuner. It is not in the registry, because it belongs to the engine.
        @return The same facts for every instance. */
    static const ModuleInfo& moduleInfo();
    Tuner();

    void prepare(double sampleRate, int maxBlockSize) override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;

    /** The last measurement.
        @return See Reading::valid().
        @par Thread
        Any. */
    [[nodiscard]] Reading reading() const noexcept;
    /** Whether the tuner is switched on.
        @return Value of the parameter "enabled". */
    [[nodiscard]] bool isOn() const noexcept { return enabled.get(); }

private:
    static constexpr double kAnalysisRate = 8000, kLowest = 28, kHighest = 1000;

    void analyze(float sample) noexcept;
    void finishWindow() noexcept;
    void clearWindow() noexcept;

    ParameterRef<bool> enabled, muteWhileTuning;
    ParameterRef<float> referencePitch;

    std::array<Biquad, 3> lowPass; ///< The second channel stays unused, the tuner hears the sum of both.
    Biquad highPass;
    double analysisRate = kAnalysisRate;
    int decimation = 6, decimationCounter = 0;
    int shortestLag = 1, longestLag = 1;
    int windowLength = 1, windowCounter = 0;

    std::vector<float> history; ///< Written twice, so that the newest values are always contiguous.
    int historyIndex = 0;
    std::vector<float> correlation, energy, normalized;

    bool wasEnabled = false;
    LinearRamp outputGain;
    std::atomic<float> frequency{0};
};

} // namespace gtr

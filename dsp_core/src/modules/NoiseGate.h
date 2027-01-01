#pragma once

#include "gtr/core/IAudioModule.h"
#include "gtr/dsp/Filters.h"

#include <atomic>
#include <vector>

namespace gtr
{

/**
    Silences the pauses. The clean guitar at the input of the rig opens and closes the gate, wherever the gate itself is.
    Behind a high-gain preamp noise and notes are equally loud, but at the input they are easy to tell apart.

    It closes below the threshold, or with "Mute Detection" earlier, when the level suddenly drops far below what was just played.
   This is what damping the strings looks like. Handling noise afterwards is often louder than any sensible threshold.
*/
class NoiseGate final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo();
    explicit NoiseGate(const ModuleContext&);

    void prepare(double sampleRate, int maxBlockSize) override;
    void listen(const AudioBuffer& guitar) noexcept override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;

    /** The level of the guitar, which shows where the threshold has to be. */
    [[nodiscard]] std::string status() const override;

private:
    ParameterRef<float> threshold, hysteresis, attack, hold, release, reduction;
    ParameterRef<bool> muteDetection;
    ParameterRef<float> muteDrop, muteMemory;

    double sampleRate = 48000;
    Biquad rumble; ///< Together with `hiss` this leaves the range in which strings are loud and noise is not.
    OnePole hiss;
    float recent = 0.0f; ///< Follows the playing. Falls faster than a ringing note, but slower than a damped one.
    bool isOpen = false;
    int samplesToHold = 0;
    float gain = 0.0f;
    std::vector<float> gains; ///< For the block that listen() has heard.
    int gainsReady = 0;

    float meter = 0.0f;
    std::atomic<float> shownLevel{0.0f};
    std::atomic<bool> shownOpen{false};
};

} // namespace gtr

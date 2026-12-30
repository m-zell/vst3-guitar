#pragma once

#include <vector>

namespace gtr
{

enum class Enclosure
{
    Open1x10,
    Open1x12,
    Open2x12,
    Closed4x12
};

inline constexpr int kNumEnclosures = 4;

/**
    Calculates the impulse response of a stock enclosure for a sample rate.

    The responses are synthetic: speaker resonance, cone break-up, roll-off, the time differences between several
    speakers and the reflections inside of the box, set by ear and by typical published curves. No recording is
    involved, so there are no rights to clear. The microphone is not included, see MicrophoneModel.
*/
std::vector<float> synthesizeCabinet(Enclosure enclosure, double sampleRate);

} // namespace gtr

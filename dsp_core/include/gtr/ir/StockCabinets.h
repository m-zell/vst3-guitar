#pragma once

#include <vector>

namespace gtr
{

/** The speaker cabinets that need no file. */
enum class Enclosure
{
    Open1x10,  ///< One 10 inch speaker, open at the back.
    Open1x12,  ///< One 12 inch speaker, open at the back.
    Open2x12,  ///< Two 12 inch speakers, open at the back.
    Closed4x12 ///< Four 12 inch speakers in a closed box.
};

inline constexpr int kNumEnclosures = 4; ///< Number of values of Enclosure.

/** Calculates the impulse response of a stock enclosure for a sample rate.
    The responses are synthetic: speaker resonance, cone break-up, roll-off, the time differences between several speakers and
    the reflections inside of the box, set by ear and by typical published curves. No recording is involved, so there are no
    rights to clear. The microphone is not included, see MicrophoneModel.
    @param enclosure  The cabinet.
    @param sampleRate In hertz.
    @return Input for PreparedIr. */
std::vector<float> synthesizeCabinet(Enclosure enclosure, double sampleRate);

} // namespace gtr

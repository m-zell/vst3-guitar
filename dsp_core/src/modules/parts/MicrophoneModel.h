#pragma once

#include "gtr/core/AudioBuffer.h"
#include "gtr/dsp/DelayLine.h"
#include "gtr/dsp/Filters.h"
#include "gtr/dsp/Smoothing.h"

namespace gtr
{

/**
    Colours a cabinet like a microphone in front of it.

    Moving from the centre to the edge of the cone removes treble and adds some body. Moving away weakens the
    proximity effect of directional microphones and brings in the reflection from the floor, whose longer way is
    calculated from the geometry and causes a comb filter. All of it runs behind the convolution, so the controls move
    smoothly and also work on impulse responses that were loaded from a file.
*/
class MicrophoneModel
{
public:
    enum class Type
    {
        Dynamic,
        Ribbon,
        Condenser
    };

    void prepare(double sampleRate);
    void reset() noexcept;
    void process(AudioBuffer& buffer, Type type, float position, float distanceInCm) noexcept;

private:
    enum Value
    {
        LowCut,
        LowShelf,
        PeakFrequency,
        PeakGain,
        HighShelf,
        HighCut,
        AxisShelf,
        AxisBody,
        FloorDelay,
        FloorGain,
        NumValues
    };

    double sampleRate = 48000;
    std::array<BlockSmoother, NumValues> values;
    Biquad lowCut, lowShelf, peak, highShelf, highCut, axisShelf, axisBody;
    DelayLine floorPath;
    OnePole floorAbsorption;
    LinearRamp floorDelay, floorGain;
};

} // namespace gtr

#include "MicrophoneModel.h"

#include <array>

namespace gtr
{

namespace
{

struct Character
{
    float lowCut, peakFrequency, peakGain, highShelf, highCut;
    float proximityDb; // directly in front of the speaker
};

constexpr std::array<Character, 3> characters{{
    {75.0f, 5200.0f, 5.0f, -1.0f, 13000.0f, 5.0f}, // dynamic: presence peak, little below 80 Hz
    {35.0f, 1800.0f, 1.0f, -5.5f, 11000.0f, 8.0f}, // ribbon: dark and full, figure of eight
    {25.0f, 9000.0f, 2.5f, 2.0f, 20000.0f, 3.5f},  // condenser: open and even
}};

constexpr double kSpeakerHeightCm = 45.0, kSpeedOfSoundCmPerSecond = 34300.0;

} // namespace

void MicrophoneModel::prepare(double newSampleRate)
{
    sampleRate = newSampleRate;
    floorPath.prepare(int(sampleRate * 2 * kSpeakerHeightCm / kSpeedOfSoundCmPerSecond) + 8);
    floorAbsorption.setCutoff(sampleRate, 4000);
    floorDelay.prepare(sampleRate, 0.05);
    floorGain.prepare(sampleRate, 0.05);
    reset();
}

void MicrophoneModel::reset() noexcept
{
    for (auto* filter : {&lowCut, &lowShelf, &peak, &highShelf, &highCut, &axisShelf, &axisBody})
        filter->reset();
    floorPath.reset();
    floorAbsorption.reset();
    floorDelay.restart();
    floorGain.restart();
    for (auto& value : values)
        value.invalidate();
}

void MicrophoneModel::process(AudioBuffer& buffer, Type type, float position, float distance) noexcept
{
    const auto& mic = characters[size_t(type)];
    const auto direct = double(distance) + 1.0;
    const auto reflected = std::sqrt(direct * direct + 4 * kSpeakerHeightCm * kSpeakerHeightCm);

    std::array<bool, NumValues> moved{};
    const auto advance = [&](Value value, float target) { moved[value] = values[value].advance(target); };
    advance(LowCut, mic.lowCut);
    advance(LowShelf, mic.proximityDb / (1.0f + distance / 6.0f));
    advance(PeakFrequency, mic.peakFrequency);
    advance(PeakGain, mic.peakGain);
    advance(HighShelf, mic.highShelf);
    advance(HighCut, mic.highCut);
    advance(AxisShelf, 1.5f - 10.5f * position);
    advance(AxisBody, 2.5f * position);

    const auto value = [&](Value index) { return double(values[index].value()); };
    using C = BiquadCoefficients;
    if (moved[LowCut])
        lowCut.set(C::highPass(sampleRate, value(LowCut)));
    if (moved[LowShelf])
        lowShelf.set(C::lowShelf(sampleRate, 190, value(LowShelf)));
    if (moved[PeakFrequency] || moved[PeakGain])
        peak.set(C::peak(sampleRate, value(PeakFrequency), 0.9, value(PeakGain)));
    if (moved[HighShelf])
        highShelf.set(C::highShelf(sampleRate, 5500, value(HighShelf)));
    if (moved[HighCut])
        highCut.set(C::lowPass(sampleRate, value(HighCut)));
    if (moved[AxisShelf])
        axisShelf.set(C::highShelf(sampleRate, 2300, value(AxisShelf)));
    if (moved[AxisBody])
        axisBody.set(C::peak(sampleRate, 380, 0.7, value(AxisBody)));

    for (auto* filter : {&lowCut, &lowShelf, &peak, &highShelf, &highCut, &axisShelf, &axisBody})
        filter->process(buffer);

    // Both ways grow with the distance and only their difference matters, so the direct sound is never delayed
    floorDelay.setTarget(float(std::max(1.0, (reflected - direct) / kSpeedOfSoundCmPerSecond * sampleRate)));
    floorGain.setTarget(float(0.6 * direct / reflected));
    for (int i = 0; i < buffer.numFrames(); ++i)
    {
        const auto delay = floorDelay.next(), gain = floorGain.next();
        for (int channel = 0; channel < kNumChannels; ++channel)
        {
            auto& sample = buffer.channel(channel)[i];
            floorPath.write(channel, sample);
            sample += gain * floorAbsorption.lowPass(channel, floorPath.read(channel, delay));
        }
        floorPath.advance();
    }
}

} // namespace gtr

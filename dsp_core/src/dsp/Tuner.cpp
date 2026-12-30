#include "gtr/dsp/Tuner.h"

#include <algorithm>
#include <cmath>

namespace gtr
{

const ModuleInfo& Tuner::moduleInfo()
{
    static const ModuleInfo info{"utility.tuner", "Tuner", ModuleCategory::Utility};
    return info;
}

Tuner::Tuner()
    : ModuleBase(moduleInfo()), enabled(add(ParameterInfo::toggle("enabled", "On", false))),
      muteWhileTuning(add(ParameterInfo::toggle("mute", "Mute While Tuning", true))),
      referencePitch(add(ParameterInfo::continuous("reference", "Reference Pitch", 415, 466, 440, "Hz")))
{
}

void Tuner::prepare(double sampleRate, int)
{
    decimation = std::max(1, int(std::lround(sampleRate / kAnalysisRate)));
    analysisRate = sampleRate / decimation;
    shortestLag = int(analysisRate / kHighest);
    longestLag = int(std::ceil(analysisRate / kLowest));
    windowLength = int(0.1 * analysisRate);

    // Below the range of the fundamental hum disappears, above it most harmonics
    highPass.set(BiquadCoefficients::highPass(sampleRate, 25));
    lowPass[0].set(BiquadCoefficients::lowPass(sampleRate, 1100, 0.5176));
    lowPass[1].set(BiquadCoefficients::lowPass(sampleRate, 1100, 0.7071));
    lowPass[2].set(BiquadCoefficients::lowPass(sampleRate, 1100, 1.9319));

    history.assign(size_t(longestLag + 2) * 2, 0.0f);
    correlation.assign(size_t(longestLag + 2), 0.0f);
    energy = normalized = correlation;
    outputGain.prepare(sampleRate, 0.01);
    reset();
}

void Tuner::reset() noexcept
{
    for (auto& filter : lowPass)
        filter.reset();
    highPass.reset();
    std::fill(history.begin(), history.end(), 0.0f);
    historyIndex = decimationCounter = 0;
    clearWindow();
    outputGain.restart();
    frequency.store(0, std::memory_order_relaxed);
}

void Tuner::clearWindow() noexcept
{
    std::fill(correlation.begin(), correlation.end(), 0.0f);
    std::fill(energy.begin(), energy.end(), 0.0f);
    windowCounter = 0;
}

void Tuner::process(AudioBuffer& buffer) noexcept
{
    const auto on = enabled.get();
    if (on != wasEnabled)
    {
        wasEnabled = on;
        clearWindow();
        frequency.store(0, std::memory_order_relaxed);
    }

    auto* left = buffer.channel(0);
    auto* right = buffer.channel(1);
    if (on)
        for (int i = 0; i < buffer.numFrames(); ++i)
        {
            auto sample = highPass.process(0, 0.5f * (left[i] + right[i]));
            for (auto& filter : lowPass)
                sample = filter.process(0, sample);
            if (++decimationCounter >= decimation)
            {
                decimationCounter = 0;
                analyze(sample);
            }
        }

    outputGain.setTarget(on && muteWhileTuning.get() ? 0.0f : 1.0f);
    if (!outputGain.isMoving() && outputGain.value() == 1.0f)
        return;
    for (int i = 0; i < buffer.numFrames(); ++i)
    {
        const auto gain = outputGain.next();
        left[i] *= gain;
        right[i] *= gain;
    }
}

void Tuner::analyze(float sample) noexcept
{
    const auto length = longestLag + 2;
    historyIndex = historyIndex == 0 ? length - 1 : historyIndex - 1;
    history[size_t(historyIndex)] = history[size_t(historyIndex + length)] = sample;

    const auto* past = history.data() + historyIndex; // past[lag] is the sample `lag` steps ago
    const auto square = sample * sample;
    for (int lag = 0; lag < length; ++lag)
    {
        correlation[size_t(lag)] += sample * past[lag];
        energy[size_t(lag)] += square + past[lag] * past[lag];
    }
    if (++windowCounter >= windowLength)
        finishWindow();
}

void Tuner::finishWindow() noexcept
{
    const auto loud = correlation[0] / float(windowLength) > 1e-8f; // -80 dB
    for (size_t lag = 0; lag < normalized.size(); ++lag)
        normalized[lag] = energy[lag] > 0 ? 2.0f * correlation[lag] / energy[lag] : 0.0f;
    clearWindow();

    const auto isPeak = [&](int lag)
    { return normalized[size_t(lag)] >= normalized[size_t(lag - 1)] && normalized[size_t(lag)] > normalized[size_t(lag + 1)]; };

    // The first peak that is nearly as high as the highest one belongs to the fundamental
    float highest = 0;
    auto lag = shortestLag;
    while (lag < longestLag && normalized[size_t(lag)] > 0) // skip the slope that belongs to lag 0
        ++lag;
    const auto start = lag;
    for (; lag <= longestLag; ++lag)
        if (isPeak(lag))
            highest = std::max(highest, normalized[size_t(lag)]);
    if (!loud || highest < 0.8f)
        return frequency.store(0, std::memory_order_relaxed);
    for (lag = start; lag <= longestLag; ++lag)
        if (isPeak(lag) && normalized[size_t(lag)] > 0.92f * highest)
            break;

    const auto refine = [&](int peak)
    {
        const double a = normalized[size_t(peak - 1)], b = normalized[size_t(peak)], c = normalized[size_t(peak + 1)];
        const auto curvature = a - 2 * b + c;
        return peak + (curvature < 0 ? std::clamp(0.5 * (a - c) / curvature, -0.5, 0.5) : 0.0);
    };

    // Later periods divide the remaining error by their number
    auto period = refine(lag);
    for (int multiple = 2; multiple * period + 1 < longestLag; ++multiple)
    {
        auto candidate = int(std::lround(multiple * period));
        for (const auto near : {candidate - 1, candidate + 1})
            if (normalized[size_t(near)] > normalized[size_t(candidate)])
                candidate = near;
        if (!isPeak(candidate) || normalized[size_t(candidate)] < 0.85f * highest)
            break;
        period = refine(candidate) / multiple;
    }
    frequency.store(float(analysisRate / period), std::memory_order_relaxed);
}

Tuner::Reading Tuner::reading() const noexcept
{
    Reading result;
    result.frequency = frequency.load(std::memory_order_relaxed);
    if (result.valid())
    {
        const auto note = 69.0f + 12.0f * std::log2(result.frequency / referencePitch.get());
        result.midiNote = int(std::lround(note));
        result.cents = 100.0f * (note - float(result.midiNote));
    }
    return result;
}

std::string Tuner::Reading::noteName() const
{
    static constexpr std::array names{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (!valid() || midiNote < 0)
        return "-";
    return names[size_t(midiNote % 12)] + std::to_string(midiNote / 12 - 1);
}

} // namespace gtr

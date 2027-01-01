#include "gtr/ir/StockCabinets.h"

#include "gtr/dsp/Filters.h"
#include "gtr/dsp/Math.h"
#include "gtr/ir/IRLoader.h"

#include <array>
#include <cstdint>

namespace gtr
{

namespace
{

struct Recipe
{
    double resonance, resonanceDb; // speaker in its box
    double lowCut;                 // open backs lose more bass
    double bodyDb;                 // around 400 Hz
    double breakUp, breakUpDb;     // presence peak of the cone
    double secondPeakDb;           // narrower, half an octave above
    double highCut;
    std::array<double, 4> arrivalMs;   // of each speaker at the microphone
    std::array<double, 4> arrivalGain; // 0 for speakers that do not exist
    double boxMs, boxGain;             // depth of the box and strength of its reflections
};

constexpr std::array<Recipe, size_t(kNumEnclosures)> recipes{{
    {118, 4.0, 95, 1.0, 3100, 6.0, 3.0, 5600, {0, 0, 0, 0}, {1, 0, 0, 0}, 0.9, 0.18},
    {96, 4.0, 78, 0.0, 2700, 6.5, 3.5, 5200, {0, 0, 0, 0}, {1, 0, 0, 0}, 1.2, 0.18},
    {88, 4.5, 72, -1.0, 2600, 6.5, 3.0, 5000, {0, 0.38, 0, 0}, {1, 0.35, 0, 0}, 1.5, 0.20},
    {82, 6.0, 62, -2.5, 2450, 7.5, 3.5, 4700, {0, 0.33, 0.41, 0.72}, {1, 0.32, 0.28, 0.2}, 1.9, 0.26},
}};

} // namespace

std::vector<float> synthesizeCabinet(Enclosure enclosure, double sampleRate)
{
    const auto& recipe = recipes[size_t(enclosure)];
    std::vector<float> response(size_t(0.06 * sampleRate), 0.0f);

    // A band-limited pulse between two samples keeps the timing the same at every sample rate
    const auto addPulse = [&](double milliseconds, double gain)
    {
        const auto position = milliseconds * 0.001 * sampleRate;
        const auto index = size_t(position);
        const auto fraction = position - double(index);
        if (index + 1 < response.size())
        {
            response[index] += float(gain * (1 - fraction));
            response[index + 1] += float(gain * fraction);
        }
    };

    // The sound inside of the box returns through the cone, weaker and more diffuse each time
    uint32_t random = 0x9E3779B9u + uint32_t(enclosure);
    const auto nextRandom = [&]
    {
        random = random * 1664525u + 1013904223u;
        return double(random >> 8) / double(1u << 24);
    };
    for (size_t speaker = 0; speaker < recipe.arrivalMs.size(); ++speaker)
    {
        if (recipe.arrivalGain[speaker] == 0)
            continue;
        addPulse(recipe.arrivalMs[speaker], recipe.arrivalGain[speaker]);
        auto gain = recipe.boxGain * recipe.arrivalGain[speaker];
        for (int bounce = 1; bounce <= 14; ++bounce)
        {
            gain *= 0.72;
            const auto time = recipe.arrivalMs[speaker] + recipe.boxMs * (bounce + 0.45 * nextRandom());
            addPulse(time, (bounce % 2 ? -gain : gain) * (0.6 + 0.4 * nextRandom()));
        }
    }

    using C = BiquadCoefficients;
    const std::array shaping{
        C::highPass(sampleRate, recipe.lowCut, 0.8),
        C::peak(sampleRate, recipe.resonance, 1.6, recipe.resonanceDb),
        C::peak(sampleRate, 420, 0.8, recipe.bodyDb),
        C::peak(sampleRate, 1250, 1.2, -2.0),
        C::peak(sampleRate, recipe.breakUp, 1.1, recipe.breakUpDb),
        C::peak(sampleRate, recipe.breakUp * 1.42, 3.0, recipe.secondPeakDb),
        C::lowPass(sampleRate, recipe.highCut, 0.6),
        C::lowPass(sampleRate, recipe.highCut * 1.15, 1.0),
    };
    for (const auto& coefficients : shaping)
    {
        Biquad filter;
        filter.set(coefficients);
        for (auto& sample : response)
            sample = filter.process(0, sample);
    }

    const auto fade = response.size() / 4;
    double energy = 0;
    for (size_t i = 0; i < response.size(); ++i)
    {
        if (const auto left = response.size() - 1 - i; left < fade)
            response[i] *= float(left) / float(fade);
        energy += double(response[i]) * response[i];
    }
    for (auto& sample : response)
        sample = float(sample * unitEnergyGain(energy, sampleRate));
    return response;
}

} // namespace gtr

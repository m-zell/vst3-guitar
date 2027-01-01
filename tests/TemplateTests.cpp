#include "RealtimeGuard.h"
#include "TestHelpers.h"
#include "doctest.h"
#include "gtr/Engine.h"
#include "gtr/state/RigTemplates.h"

#include <algorithm>
#include <set>

using namespace gtr;
using namespace test;

TEST_SUITE_BEGIN("templates");

namespace
{

constexpr int kBlock = 256;

/** Appends the main bus to the result. */
void play(Engine& engine, const Signal& input, size_t start, size_t end, Signal& result)
{
    Signal right(kBlock);
    for (; start < end; start += kBlock)
    {
        result.resize(result.size() + kBlock);
        const float* inputs[] = {input.data() + start};
        float* outputs[] = {result.data() + result.size() - kBlock, right.data()};
        engine.process(inputs, 1, outputs, 2, kBlock);
    }
}

/** A chord that is struck again and again, so that it never fades away. */
Signal strumming(int length)
{
    Signal result(size_t(length), 0.0f);
    for (const auto frequency : {110.0, 164.8, 220.0})
    {
        const auto note = pluck(frequency, 48000, 12000);
        for (size_t i = 0; i < result.size(); ++i)
            result[i] += 0.5f * note[i % note.size()];
    }
    return result;
}

/** Loudest and quietest 5 ms. */
struct Range
{
    double quietest = 1e9, loudest = 0;
};
Range levels(const Signal& signal, size_t start, size_t end)
{
    Range range;
    for (; start + 240 <= end; start += 60)
    {
        const auto level = rms({signal.begin() + std::ptrdiff_t(start), signal.begin() + std::ptrdiff_t(start + 240)});
        range.quietest = std::min(range.quietest, level);
        range.loudest = std::max(range.loudest, level);
    }
    return range;
}

/** The ear pays little attention to the lowest frequencies. */
Signal withoutBass(Signal signal)
{
    float low = 0;
    for (auto& sample : signal)
    {
        low += 0.04f * (sample - low); // 300 Hz
        sample -= low;
    }
    return signal;
}

/** What is left above the range of a guitar speaker. A click shows up here. */
Signal treble(Signal signal)
{
    for (int pass = 0; pass < 6; ++pass)
        for (size_t i = signal.size() - 1; i > 0; --i)
            signal[i] = 0.5f * (signal[i] - signal[i - 1]);
    signal[0] = 0;
    return signal;
}

} // namespace

TEST_CASE("templates have unique names and are the default rig with other settings")
{
    const auto base = makeDefaultPreset().graph;
    std::set<std::string> ids, names;
    for (const auto& entry : rigTemplates())
    {
        CAPTURE(entry.id);
        CHECK(ids.insert(entry.id).second);
        CHECK(names.insert(entry.name).second);
        CHECK(findRigTemplate(entry.id) == &entry);
        CHECK(entry.graph.find(entry.mainNode) != nullptr);
        CHECK(entry.graph.connections() == base.connections());
        REQUIRE(entry.graph.nodes().size() == base.nodes().size());

        Engine engine(builtinRegistry());
        const auto latency = engine.latencySamples();
        REQUIRE(engine.setGraph(entry.graph));
        CHECK(engine.latencySamples() == latency);
        for (size_t i = 0; i < base.nodes().size(); ++i)
        {
            const auto& node = entry.graph.nodes()[i];
            CHECK(node.id == base.nodes()[i].id);
            CHECK(node.type == base.nodes()[i].type);
            for (const auto& [id, value] : node.state.parameters) // finds typing errors and values out of range
            {
                const auto* parameter = engine.findParameter(node.id + "/" + id);
                REQUIRE(parameter != nullptr);
                CHECK(double(parameter->value()) == doctest::Approx(value));
            }
        }
    }
    CHECK(findRigTemplate("unknown") == nullptr);
}

TEST_CASE("templates are equally loud, only the lead sound stands out")
{
    const auto input = strumming(48128);
    std::vector<double> loudness;
    for (const auto& entry : rigTemplates())
    {
        Engine engine(builtinRegistry());
        REQUIRE(engine.setGraph(entry.graph));
        engine.prepare(48000);
        Signal output;
        play(engine, input, 0, input.size(), output);
        loudness.push_back(toDb(rms(withoutBass(output), 9600)));
        MESSAGE(entry.id << " " << loudness.back() << " dB, peak " << toDb(peak(output)));
        CHECK(peak(output) < 1.0f);
    }
    REQUIRE(loudness.size() == 4);
    CHECK(std::abs(loudness[1] - loudness[0]) < 3);
    CHECK(std::abs(loudness[2] - loudness[0]) < 3);
    CHECK(loudness[3] - loudness[2] > 1);
}

TEST_CASE("switching while playing neither clicks nor leaves a gap")
{
    const auto input = strumming(38400);
    const size_t change = 19200;

    auto ownRouting = rigTemplates().front().graph;
    ownRouting.addNode("extra", "effect.chorus");
    REQUIRE(ownRouting.insertBetween("cab_a", "path_a", "extra"));
    std::vector<const AudioGraph*> graphs{&ownRouting};
    for (const auto& entry : rigTemplates())
        graphs.push_back(&entry.graph);

    for (size_t from = 0; from < graphs.size(); ++from)
        for (size_t to = 1; to < graphs.size(); ++to)
        {
            if (from == to)
                continue;
            CAPTURE(from);
            CAPTURE(to);
            Engine engine(builtinRegistry());
            REQUIRE(engine.setGraph(*graphs[from]));
            engine.prepare(48000);
            Signal output;
            play(engine, input, 0, change, output);
            REQUIRE(engine.setGraph(*graphs[to]));
            play(engine, input, change, input.size(), output);

            const auto before = levels(output, 7200, change), after = levels(output, change + 9600, input.size());
            const auto during = levels(output, change, change + 7200);
            // Another routing needs the short fade of a new graph, the templates among themselves do not
            CHECK(toDb(during.quietest / std::min(before.quietest, after.quietest)) > (from == 0 ? -8 : -1));
            CHECK(toDb(during.loudest / std::max(before.loudest, after.loudest)) < 1);

            const auto high = treble(output);
            const auto part = [&](size_t start, size_t end)
            { return peak({high.begin() + std::ptrdiff_t(start), high.begin() + std::ptrdiff_t(end)}); };
            const auto usual = std::max(part(7200, change), part(change + 9600, input.size()));
            CHECK(toDb(part(change, change + 7200) / usual) < 1);
        }
}

TEST_CASE("the audio thread neither allocates nor locks while templates change")
{
    Engine engine(builtinRegistry());
    engine.prepare(48000);
    const auto input = strumming(kBlock * 20);
    Signal left(input.size()), right(input.size());
    const float* inputs[] = {input.data()};
    float* outputs[] = {left.data(), right.data()};
    for (const auto& entry : rigTemplates())
    {
        REQUIRE(engine.setGraph(entry.graph));
        const RealtimeGuard guard;
        engine.process(inputs, 1, outputs, 2, int(input.size()));
        const auto violations = guard.violations();
        CHECK(violations == 0);
    }
}

TEST_SUITE_END();

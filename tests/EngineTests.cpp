#include "RealtimeGuard.h"
#include "TestHelpers.h"
#include "doctest.h"
#include "gtr/Engine.h"
#include "gtr/dsp/Filters.h"
#include "gtr/ir/StockCabinets.h"
#include "gtr/ir/WavFile.h"
#include "gtr/dsp/Math.h"
#include "gtr/state/RigTemplates.h"

#include <atomic>
#include <chrono>
#include <thread>

using namespace gtr;
using namespace test;

TEST_SUITE_BEGIN("engine");

namespace
{

/** Plays a mono signal and returns the main bus. */
Signal play(Engine& engine, const Signal& input, int blockSize = 256)
{
    Signal left(input.size()), right(input.size());
    for (int start = 0; start < int(input.size()); start += blockSize)
    {
        const float* inputs[] = {input.data() + start};
        float* outputs[] = {left.data() + start, right.data() + start};
        engine.process(inputs, 1, outputs, 2, std::min(blockSize, int(input.size()) - start));
    }
    return left;
}

} // namespace

TEST_CASE("the default rig plays at a sensible level and knows its latency")
{
    Engine engine(builtinRegistry());
    engine.prepare(48000);
    CHECK(engine.graph().nodes().size() == 15);
    CHECK(engine.latencySamples() == 108); // overdrive, distortion, preamp and power amp, 27 samples each

    const auto input = pluck(110, 48000, 24000);
    const auto clean = toDb(rms(play(engine, input)) / rms(input));
    CHECK(clean > -9);
    CHECK(clean < 9);

    engine.findParameter("path_a/mute")->setValue(1);
    engine.findParameter("path_b/mute")->setValue(0);
    const auto highGain = toDb(rms(play(engine, input)) / rms(input));
    CHECK(highGain > -6);
    CHECK(highGain < 12);
}

TEST_CASE("the gate in the effects loop follows the guitar and not the distorted signal")
{
    // Noise at -70 dB, then a note over it, then only the noise again
    auto input = noise(3e-4f, 96000);
    const auto note = pluck(110, 48000, 24000);
    for (size_t i = 0; i < note.size(); ++i)
        input[24000 + i] += note[i];

    const auto playWith = [&](bool gated)
    {
        Engine engine(builtinRegistry());
        engine.prepare(48000);
        engine.findParameter("path_a/mute")->setValue(1);
        engine.findParameter("path_b/mute")->setValue(0);
        engine.findParameter("preamp_b/gain")->setValue(9);
        engine.findParameter("gate_b/bypass")->setValue(!gated);
        return play(engine, input);
    };
    const auto open = playWith(false), gated = playWith(true);
    const auto part = [](const Signal& signal, int start, int end)
    { return Signal(signal.begin() + start, signal.begin() + end); };

    CHECK(toDb(rms(part(open, 84000, 96000))) > -50); // the preamp makes the noise loud
    CHECK(toDb(rms(part(gated, 84000, 96000))) < -90);
    CHECK(toDb(rms(part(gated, 12000, 24000))) < -90);

    // The note itself is untouched, from its first samples to its end
    float difference = 0;
    for (size_t i = 24200; i < 48000; ++i)
        difference = std::max(difference, std::abs(gated[i] - open[i]));
    CHECK(difference < 0.02f * peak(open));
}

TEST_CASE("the input level does not change when a gate opens and closes")
{
    // Noise below the threshold, which 12 dB more would lift above it, and a note in the middle
    auto input = noise(1e-3f, 96000);
    const auto note = pluck(110, 48000, 24000);
    for (size_t i = 0; i < note.size(); ++i)
        input[24000 + i] += note[i];

    AudioGraph graph;
    graph.addNode("gate", "effect.noise_gate").state.parameters["threshold"] = -50;
    graph.connectChain({"input", "gate", "output.main"});
    const auto playAt = [&](double level)
    {
        Engine engine(builtinRegistry());
        REQUIRE(engine.setGraph(graph));
        engine.findParameter("input/level")->setValue(level);
        engine.prepare(48000);
        return play(engine, input);
    };
    const auto normal = playAt(0), louder = playAt(12);
    const auto gain = decibelsToGain(12);
    float difference = 0;
    for (size_t i = 0; i < normal.size(); ++i)
        difference = std::max(difference, std::abs(louder[i] - gain * normal[i]));
    CHECK(difference < 1e-5f);
    CHECK(peak(normal) > 0.1f);
    CHECK(toDb(peak({louder.begin(), louder.begin() + 24000})) < -100);
}

TEST_CASE("the output does not depend on the block size or the sample type")
{
    const auto input = pluck(110, 48000, 9600);
    const auto playWith = [&](int blockSize)
    {
        Engine engine(builtinRegistry());
        engine.prepare(48000);
        engine.findParameter("path_b/mute")->setValue(0);
        return play(engine, input, blockSize);
    };
    const auto reference = playWith(64);
    CHECK(playWith(9600) == reference);

    // Controls move once per engine block, so other sizes differ a little while a control settles at the start
    const auto odd = playWith(37);
    float difference = 0;
    for (size_t i = 0; i < odd.size(); ++i)
        difference = std::max(difference, std::abs(odd[i] - reference[i]));
    CHECK(difference < 1e-3f);
}

TEST_CASE("the guard notices allocations, otherwise the next test would prove nothing")
{
#if !defined(__SANITIZE_ADDRESS__) && !defined(__SANITIZE_THREAD__)
    const RealtimeGuard guard;
    auto* volatile memory = new int(1);
    delete memory;
    const auto violations = guard.violations();
    CHECK(violations >= 2);
#endif
}

TEST_CASE("the audio thread never allocates or locks, whatever happens around it")
{
    TemporaryFile file("ir.wav");
    REQUIRE(writeWavFile(file.path(), {44100, {synthesizeCabinet(Enclosure::Open2x12, 44100)}}));

    Engine engine(builtinRegistry());
    engine.prepare(48000);
    const auto input = pluck(110, 48000, 4800);
    Signal left(input.size()), right(input.size());
    const float* inputs[] = {input.data(), input.data()};
    float* outputs[] = {left.data(), right.data(), nullptr, nullptr, right.data()};

    int violations = 0;
    const auto playGuarded = [&]
    {
        const RealtimeGuard guard;
        engine.process(inputs, 2, outputs, 5, int(input.size()));
        violations += guard.violations();
    };

    playGuarded();
    CHECK(violations == 0);

    // Every parameter, one after the other, to both ends
    for (const auto& entry : engine.parameters())
        for (const auto value : {0.0, 1.0})
        {
            engine.setHostValue(entry.slot, value);
            const RealtimeGuard guard;
            engine.process(inputs, 2, outputs, 5, 512);
            violations += guard.violations();
        }
    CHECK(violations == 0);

    // A new impulse response arrives
    REQUIRE(engine.module("cab_a")->setProperty("ir_file", file.path()));
    engine.findParameter("cab_a/source")->setValue(1);
    engine.impulseLoader().waitUntilIdle();
    playGuarded();
    REQUIRE(engine.module("cab_a")->setProperty("ir_file", file.path()));
    engine.impulseLoader().waitUntilIdle();
    playGuarded();
    CHECK(violations == 0);

    // The graph changes, twice in a row
    auto graph = engine.graph();
    graph.addNode("chorus2", "effect.chorus");
    CHECK(graph.insertBetween("cab_a", "path_a", "chorus2"));
    REQUIRE(engine.setGraph(graph));
    graph.removeNode("chorus2");
    graph.connect("cab_a", "path_a");
    REQUIRE(engine.setGraph(graph));
    playGuarded();
    engine.reset();
    playGuarded();
    CHECK(violations == 0);
}

TEST_CASE("an impulse response from a file replaces the stock cabinet and survives a new sample rate")
{
    TemporaryFile file("ir.wav");
    Signal click(200, 0.0f);
    click[0] = 1.0f;
    REQUIRE(writeWavFile(file.path(), {48000, {click}}));

    ModuleRegistry registry;
    registerBuiltinModules(registry);
    Engine engine(registry);
    AudioGraph graph;
    auto& cabinet = graph.addNode("cab", "cab.speaker");
    cabinet.state.parameters = {{"source", 1}, {"mic_on", 0}};
    cabinet.state.properties = {{"ir_file", file.path()}};
    graph.connectChain({"input", "cab", "output.main"});
    REQUIRE(engine.setGraph(graph));

    for (const auto rate : {48000.0, 96000.0, 48000.0})
    {
        engine.prepare(rate);
        const auto input = sine(1000, 0.5, rate, 4800); // noise would reach above the range of the file at 96 kHz
        CHECK(engine.module("cab")->status().empty());
        const auto output = play(engine, input);
        CHECK(rms(output, 480) == doctest::Approx(rms(input, 480)).epsilon(0.05));
        if (rate == 48000)
            CHECK(output[2000] == doctest::Approx(input[2000]).epsilon(1e-3));
    }

    // A missing file leaves the module usable and keeps the path for the day the file returns
    cabinet.state.properties = {{"ir_file", "/does/not/exist.wav"}};
    Engine other(registry);
    REQUIRE(other.setGraph(graph));
    other.prepare(48000);
    CHECK(rms(play(other, sine(1000, 0.5, 48000, 4800))) > 0.01);
    CHECK(other.module("cab")->status().find("exist.wav") != std::string::npos);
    CHECK(other.graph().nodes()[0].state.properties.at("ir_file") == "/does/not/exist.wav");
}

TEST_CASE("presets restore graph, parameters, tuner, file paths and host slots")
{
    Engine engine(builtinRegistry());
    auto graph = engine.graph();
    graph.addNode("od2", "effect.overdrive", "Second Overdrive").state.parameters["drive"] = 7.5;
    CHECK(graph.insertBetween("distortion", "preamp_b", "od2"));
    graph.find("cab_b")->state.properties["ir_file"] = "/some/where/\xC3\xA4.wav";
    REQUIRE(engine.setGraph(graph));
    engine.findParameter("preamp_a/treble")->setValue(8.25);
    engine.findParameter("chorus/bypass")->setValue(0);
    engine.findParameter("tuner/reference")->setValue(432);
    engine.findParameter("output.main/level")->setValue(-4.5);

    TemporaryFile file("preset.json");
    auto saved = engine.savePreset("My Rig");
    saved.rigTemplate = "velvet_ember";
    REQUIRE(savePresetFile(file.path(), saved));
    Preset loaded;
    REQUIRE(loadPresetFile(file.path(), loaded));
    CHECK(loaded.name == "My Rig");
    CHECK(loaded.rigTemplate == "velvet_ember");

    Engine other(builtinRegistry());
    REQUIRE(other.loadPreset(loaded));
    CHECK(presetToJson(other.savePreset("My Rig")) == presetToJson(engine.savePreset("My Rig")));
    CHECK(other.findParameter("preamp_a/treble")->value() == 8.25f);
    CHECK(other.findParameter("od2/drive")->value() == 7.5f);
    CHECK(other.findParameter("tuner/reference")->value() == 432);
    CHECK(other.findParameter("output.main/level")->value() == -4.5f);
    CHECK(other.graph().connections() == engine.graph().connections());
}

TEST_CASE("damaged presets change nothing")
{
    Engine engine(builtinRegistry());
    const auto before = presetToJson(engine.savePreset());
    Preset preset;
    for (const auto* text : {"", "{}", "[1]", "{\"format\":\"vst3-guitar.preset\",\"version\":1}",
                             "{\"format\":\"vst3-guitar.preset\",\"version\":99,\"graph\":{\"nodes\":[],\"connections\":[]}}"})
        CHECK_FALSE(presetFromJson(text, preset));

    preset = engine.savePreset();
    preset.graph.addNode("x", "amp.from_the_future");
    CHECK_FALSE(engine.loadPreset(preset));
    CHECK(presetToJson(engine.savePreset()) == before);
}

TEST_CASE("changing the graph while playing neither clicks nor interrupts modules that stay")
{
    ModuleRegistry registry;
    registerBuiltinModules(registry);
    Engine engine(registry);
    AudioGraph graph;
    graph.addNode("a", "utility.path");
    graph.connectChain({"input", "a", "output.main"});
    REQUIRE(engine.setGraph(graph));
    engine.prepare(48000);
    const auto* module = engine.module("a");

    const auto input = sine(100, 0.5, 48000, 9600);
    auto output = play(engine, {input.begin(), input.begin() + 4800});
    graph.addNode("b", "utility.path").state.parameters["level"] = -6;
    CHECK(graph.insertBetween("a", "output.main", "b"));
    REQUIRE(engine.setGraph(graph));
    CHECK(engine.module("a") == module);
    const auto rest = play(engine, {input.begin() + 4800, input.end()});
    output.insert(output.end(), rest.begin(), rest.end());

    float largestStep = 0;
    for (size_t i = 1; i < output.size(); ++i)
        largestStep = std::max(largestStep, std::abs(output[i] - output[i - 1]));
    CHECK(largestStep < 0.02f); // the sine itself moves by 0.0065, the 4 ms fade adds up to 0.0026
    CHECK(peak(output, 7200) == doctest::Approx(0.25f).epsilon(0.01));
}

TEST_CASE("a new module with latency does not click")
{
    const auto highPassed = [](Signal signal)
    {
        Biquad filters[3];
        for (auto& filter : filters)
        {
            filter.set(BiquadCoefficients::highPass(48000, 7000));
            for (auto& sample : signal)
                sample = filter.process(0, sample);
        }
        return signal;
    };
    Engine engine(builtinRegistry());
    AudioGraph graph;
    graph.addNode("a", "utility.path");
    graph.connectChain({"input", "a", "output.main"});
    REQUIRE(engine.setGraph(graph));
    engine.prepare(48000);

    const auto input = sine(220, 0.3, 48000, 24000);
    auto output = play(engine, {input.begin(), input.begin() + 12000});
    graph.addNode("b", "power.american_clean");
    REQUIRE(graph.insertBetween("a", "output.main", "b"));
    REQUIRE(engine.setGraph(graph));
    const auto rest = play(engine, {input.begin() + 12000, input.end()});
    output.insert(output.end(), rest.begin(), rest.end());
    CHECK(toDb(peak(highPassed(output), 2400) / 0.3) < -50);
}

TEST_CASE("a broken input sample is not heard for longer than the sound of a click")
{
    for (const auto broken : {std::nanf(""), INFINITY, -INFINITY, 1e30f})
    {
        CAPTURE(broken);
        Engine engine(builtinRegistry());
        engine.prepare(48000);
        auto input = pluck(110, 48000, 48000);
        const auto expected = play(engine, input);
        engine.reset();
        input[4800] = broken;
        const auto output = play(engine, input);
        CHECK(std::all_of(output.begin(), output.end(), [](float sample) { return std::isfinite(sample); }));
        CHECK(rms(output, 36000) == doctest::Approx(rms(expected, 36000)).epsilon(0.05));
    }
}

TEST_CASE("host values arrive while playing and while stopped")
{
    Engine engine(builtinRegistry());
    const auto slotOf = [&](const char* address)
    {
        for (const auto& entry : engine.parameters())
            if (entry.address == address)
                return entry.slot;
        return -1;
    };
    CHECK(slotOf("tuner/enabled") == 0);

    engine.setHostValue(slotOf("preamp_a/volume"), 1.0);
    engine.housekeeping();
    CHECK(engine.findParameter("preamp_a/volume")->value() == 10);

    engine.prepare(48000);
    engine.setHostValue(slotOf("preamp_a/volume"), 0.5);
    play(engine, Signal(64, 0.0f));
    CHECK(engine.findParameter("preamp_a/volume")->value() == 5);
}

TEST_CASE("the master level changes the main output alone, without clicks, and reports its peaks")
{
    const auto input = pluck(110, 48000, 24000);
    struct Buses
    {
        Signal main, right, aux, unused;
    };
    const auto playWith = [&](Engine& engine)
    {
        Buses buses{Signal(input.size()), Signal(input.size()), Signal(input.size()), Signal(input.size())};
        const float* inputs[] = {input.data()};
        float* outputs[] = {buses.main.data(), buses.right.data(), buses.aux.data(), buses.unused.data()};
        engine.process(inputs, 1, outputs, 4, int(input.size()));
        return buses;
    };
    const auto start = [](Engine& engine, double level)
    {
        engine.findParameter("output.main/level")->setValue(level);
        engine.prepare(48000);
    };

    Engine reference(builtinRegistry()), louder(builtinRegistry()), silent(builtinRegistry());
    start(reference, 0);
    start(louder, 6);
    start(silent, -60);
    const auto normal = playWith(reference), loud = playWith(louder), nothing = playWith(silent);
    CHECK(toDb(rms(loud.main) / rms(normal.main)) == doctest::Approx(6).epsilon(1e-3));
    CHECK(peak(nothing.main) == 0);
    CHECK(peak(normal.aux) > 0);
    CHECK(loud.aux == normal.aux);
    CHECK(nothing.aux == normal.aux);

    CHECK(louder.takeOutputPeaks() == std::array{peak(loud.main), peak(loud.right)});
    CHECK(louder.takeOutputPeaks() == std::array{0.0f, 0.0f});

    // The plain wire makes a click visible
    AudioGraph wire;
    wire.connect("input", "output.main");
    Engine engine(builtinRegistry());
    REQUIRE(engine.setGraph(wire));
    engine.prepare(48000);
    const auto tone = sine(100, 0.5, 48000, 4800);
    auto output = play(engine, tone);
    engine.setHostValue(Engine::kOutputLevelSlot, 0.0);
    const auto fading = play(engine, tone);
    output.insert(output.end(), fading.begin(), fading.end());
    CHECK(output.back() == 0);
    float largestStep = 0;
    for (size_t i = 1; i < output.size(); ++i)
        largestStep = std::max(largestStep, std::abs(output[i] - output[i - 1]));
    CHECK(largestStep < 0.008f); // the sine itself moves by 0.0065
}

TEST_CASE("the input level works like a louder guitar and leaves templates and older presets alone")
{
    const auto input = pluck(110, 48000, 24000);
    auto louder = input;
    for (auto& sample : louder)
        sample *= decibelsToGain(12);

    Engine raised(builtinRegistry()), reference(builtinRegistry());
    raised.findParameter("input/level")->setValue(12);
    raised.prepare(48000);
    reference.prepare(48000);
    const auto output = play(raised, input), expected = play(reference, louder);
    float difference = 0;
    for (size_t i = 0; i < output.size(); ++i)
        difference = std::max(difference, std::abs(output[i] - expected[i]));
    CHECK(difference < 1e-5f);
    CHECK(raised.takeInputPeaks()[0] == doctest::Approx(peak(louder)));

    REQUIRE(raised.setGraph(rigTemplates().back().graph));
    CHECK(raised.findParameter("input/level")->value() == 12);

    Preset saved;
    REQUIRE(presetFromJson(presetToJson(raised.savePreset()), saved));
    REQUIRE(reference.loadPreset(saved));
    CHECK(reference.findParameter("input/level")->value() == 12);
    saved.input = {}; // written before it existed
    REQUIRE(reference.loadPreset(saved));
    CHECK(reference.findParameter("input/level")->value() == 0);

    CHECK(reference.isPinned(Engine::kInputLevelSlot));
    CHECK(Engine::kInputLevelSlot == 158);
    reference.setHostValue(Engine::kInputLevelSlot, 1.0);
    play(reference, Signal(64, 0.0f));
    CHECK(reference.findParameter("input/level")->value() == 24);
}

TEST_CASE("the master level has a host parameter of its own and older presets play at 0 dB")
{
    Engine engine(builtinRegistry());
    const auto slotOf = [&](const std::string& address)
    {
        for (const auto& entry : engine.parameters())
            if (entry.address == address)
                return entry.slot;
        return -2;
    };
    CHECK(Engine::kOutputLevelSlot == 159);
    CHECK(slotOf("output.main/level") == 159);
    CHECK(engine.isPinned(159));
    CHECK_FALSE(engine.isPinned(149));

    // Written before the master output existed, with a module in the last slot
    auto old = engine.savePreset();
    old.output = {};
    old.graph.addNode("extra", "effect.chorus");
    old.hostSlots.resize(160);
    old.hostSlots[120] = "extra/rate";
    old.hostSlots[159] = "extra/depth";
    engine.findParameter("output.main/level")->setValue(-20);
    REQUIRE(engine.loadPreset(old));
    CHECK(engine.findParameter("output.main/level")->value() == 0);
    CHECK(slotOf("output.main/level") == 159);
    CHECK(slotOf("extra/rate") == 120);
    CHECK(slotOf("extra/depth") >= 0);
    CHECK(slotOf("extra/depth") < 159);

    // The volume is not part of the rig, so templates and changes of the routing leave it alone
    engine.findParameter("output.main/level")->setValue(-20);
    REQUIRE(engine.setGraph(makeDefaultPreset().graph));
    CHECK(engine.findParameter("output.main/level")->value() == -20);

    // Even with more parameters than slots it keeps its own
    auto crowded = engine.graph();
    for (int i = 0; i < 30; ++i)
        crowded.addNode("n" + std::to_string(i), "effect.distortion");
    REQUIRE(engine.setGraph(crowded));
    CHECK(slotOf("n29/bypass") == -1);
    CHECK(slotOf("output.main/level") == 159);
}

TEST_CASE("audio, main thread and loader work at the same time")
{
    TemporaryFile file("ir.wav");
    REQUIRE(writeWavFile(file.path(), {48000, {synthesizeCabinet(Enclosure::Open1x10, 48000)}}));
    Engine engine(builtinRegistry());
    engine.prepare(48000);

    std::atomic<bool> done{false};
    std::atomic<bool> finite{true};
    std::thread audio(
        [&]
        {
            const auto input = noise(0.3f, 512);
            while (!done)
                for (const auto sample : play(engine, input, 100))
                    if (!std::isfinite(sample))
                        finite = false;
        });

    const auto original = engine.graph();
    auto changed = original;
    changed.addNode("extra", "effect.distortion");
    CHECK(changed.insertBetween("overdrive", "distortion", "extra"));
    for (int i = 0; i < 40; ++i)
    {
        CHECK(engine.setGraph(i % 2 ? original : changed));
        CHECK(engine.module("cab_a")->setProperty("ir_file", file.path()));
        engine.findParameter("cab_a/source")->setValue(i % 3 != 0);
        engine.setHostValue(i % 60, 0.1 * (i % 10));
        (void)engine.savePreset();
        (void)engine.tunerReading();
        (void)engine.takeOutputPeaks();
        engine.housekeeping();
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    done = true;
    audio.join();
    CHECK(finite);
}

TEST_CASE("controls that the default rig got later do not move the host slots of the others")
{
    Engine engine(builtinRegistry());
    const auto slotOf = [](const Engine& target, const std::string& address)
    {
        for (const auto& entry : target.parameters())
            if (entry.address == address)
                return entry.slot;
        return -1;
    };
    CHECK(slotOf(engine, "gate/bypass") == 83);
    CHECK(slotOf(engine, "gate/reduction") == 88);
    CHECK(slotOf(engine, "gate_b/reduction") == 94);
    CHECK_FALSE(engine.isPinned(95));
    CHECK_FALSE(engine.isPinned(149));
    for (const auto& [address, slot] : {std::pair{"gate/hysteresis", 157}, std::pair{"gate/mute_detection", 156},
                                        std::pair{"gate_b/hysteresis", 153}, std::pair{"gate_b/mute_memory", 150}})
    {
        CHECK(slotOf(engine, address) == slot);
        CHECK(engine.isPinned(slot));
    }

    // Also for modules that were added to the rig, before and after a project is loaded
    auto graph = engine.graph();
    graph.addNode("extra", "effect.chorus");
    CHECK(graph.insertBetween("cab_a", "path_a", "extra"));
    REQUIRE(engine.setGraph(graph));
    CHECK(slotOf(engine, "extra/bypass") == 95);
    Engine other(builtinRegistry());
    REQUIRE(other.loadPreset(engine.savePreset()));
    CHECK(slotOf(other, "extra/bypass") == 95);
    CHECK(slotOf(other, "gate_b/mute_memory") == 150);
}

TEST_SUITE_END();

#include "TestHelpers.h"
#include "doctest.h"
#include "gtr/dsp/DelayLine.h"
#include "gtr/graph/GraphProcessor.h"

using namespace gtr;
using namespace test;

TEST_SUITE_BEGIN("graph");

namespace
{

/** Delays by a fixed time and multiplies. Shows that a module from outside needs no change in the framework. */
template <int Delay>
class DelayedGain final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo()
    {
        static const ModuleInfo info{"test.gain" + std::to_string(Delay), "Test", ModuleCategory::Utility};
        return info;
    }
    explicit DelayedGain(const ModuleContext&)
        : ModuleBase(moduleInfo()), gain(add(ParameterInfo::continuous("gain", "Gain", -4, 4, 1)))
    {
    }
    void prepare(double, int) override { delay.prepare(Delay); }
    void reset() noexcept override { delay.reset(); }
    [[nodiscard]] int latencySamples() const noexcept override { return Delay; }
    void process(AudioBuffer& buffer) noexcept override
    {
        delay.process(buffer, buffer);
        for (int channel = 0; channel < kNumChannels; ++channel)
            for (int i = 0; i < buffer.numFrames(); ++i)
                buffer.channel(channel)[i] *= gain.get();
    }

private:
    ParameterRef<float> gain;
    FixedDelay delay;
};

struct Fixture
{
    Fixture()
    {
        registerBuiltinModules(registry);
        registry.add<DelayedGain<0>>();
        registry.add<DelayedGain<10>>();
        registry.add<DelayedGain<37>>();
    }

    std::unique_ptr<ExecutionPlan> compile(const AudioGraph& graph)
    {
        const auto status = graph.validate(registry);
        REQUIRE_MESSAGE(status, status.error);
        ExecutionPlan::Nodes nodes;
        for (const auto& description : graph.nodes())
        {
            auto node = std::make_shared<NodeRuntime>(description.id, registry.create(description.type, {loader}));
            CHECK(node->module->loadState(description.state));
            node->bypass.setValue(description.bypassed);
            node->prepare(48000);
            nodes.push_back(node);
        }
        return std::make_unique<ExecutionPlan>(graph, nodes);
    }

    /** Left channel of every output bus. */
    static std::array<Signal, kNumOutputBuses> play(ExecutionPlan& plan, const Signal& input)
    {
        std::array<Signal, kNumOutputBuses> left, right;
        std::array<AudioBuffer, kNumOutputBuses> buffers;
        for (size_t bus = 0; bus < left.size(); ++bus)
            left[bus] = right[bus] = Signal(input.size());
        auto copy = input;
        for (int start = 0; start < int(input.size()); start += kEngineBlockSize)
        {
            const auto frames = std::min(kEngineBlockSize, int(input.size()) - start);
            for (size_t bus = 0; bus < left.size(); ++bus)
                buffers[bus] = {left[bus].data() + start, right[bus].data() + start, frames};
            const AudioBuffer block(copy.data() + start, copy.data() + start, frames);
            plan.process(block, block, buffers);
        }
        return left;
    }

    ModuleRegistry registry;
    IRLoader loader;
};

} // namespace

TEST_CASE_FIXTURE(Fixture, "invalid graphs are refused with a reason")
{
    AudioGraph loop;
    loop.addNode("a", "test.gain0");
    loop.addNode("b", "test.gain0");
    loop.connectChain({"input", "a", "b", "a"});
    CHECK_FALSE(loop.validate(registry));

    AudioGraph unknownType;
    unknownType.addNode("a", "effect.missing");
    CHECK_FALSE(unknownType.validate(registry));

    AudioGraph dangling;
    dangling.connect("input", "nowhere");
    CHECK_FALSE(dangling.validate(registry));

    AudioGraph badId;
    badId.addNode("input", "test.gain0");
    CHECK_FALSE(badId.validate(registry));

    AudioGraph twice;
    twice.connect("input", "output.main");
    twice.connect("input", "output.main");
    CHECK_FALSE(twice.validate(registry));
    CHECK_FALSE(twice.validate(registry).error.empty());
}

TEST_CASE_FIXTURE(Fixture, "parallel paths are aligned and summed")
{
    AudioGraph graph;
    graph.addNode("fast", "test.gain10").state.parameters["gain"] = 0.5;
    graph.addNode("slow", "test.gain37").state.parameters["gain"] = 0.25;
    graph.connectChain({"input", "fast", "output.main"});
    graph.connectChain({"input", "slow", "output.main"});
    graph.connect("input", "output.main");

    const auto plan = compile(graph);
    CHECK(plan->latencySamples() == 37);
    const auto input = noise(0.5f, 1000);
    const auto output = play(*plan, input)[0];
    for (size_t i = 37; i < input.size(); ++i)
        REQUIRE(output[i] == doctest::Approx(1.75f * input[i - 37]).epsilon(1e-5));
}

TEST_CASE_FIXTURE(Fixture, "an inverted path cancels an equal one, even around a bypassed module with latency")
{
    AudioGraph graph;
    graph.addNode("drive", "effect.overdrive").bypassed = true;
    graph.addNode("inverted", "utility.path").state.parameters["invert"] = 1;
    graph.connectChain({"input", "drive", "output.main"});
    graph.connectChain({"input", "inverted", "output.main"});
    const auto plan = compile(graph);
    CHECK(peak(play(*plan, noise(0.5f, 2000))[0]) == 0);
}

TEST_CASE_FIXTURE(Fixture, "paths nest and feed separate outputs with the same delay")
{
    AudioGraph graph;
    graph.addNode("a", "test.gain10").state.parameters["gain"] = 2;
    graph.addNode("b1", "test.gain0").state.parameters["gain"] = 3;
    graph.addNode("b2", "test.gain37").state.parameters["gain"] = -1;
    graph.addNode("sum", "test.gain0");
    graph.connectChain({"input", "a", "b1", "sum", "output.main"});
    graph.connectChain({"a", "b2", "sum"});
    graph.connect("b1", "output.aux1");
    graph.connect("input", "output.aux4");

    const auto plan = compile(graph);
    CHECK(plan->latencySamples() == 47);
    const auto input = noise(0.1f, 500);
    const auto outputs = play(*plan, input);
    for (size_t i = 47; i < input.size(); ++i)
    {
        REQUIRE(outputs[0][i] == doctest::Approx(4 * input[i - 47]).epsilon(1e-4));
        REQUIRE(outputs[1][i] == doctest::Approx(6 * input[i - 47]).epsilon(1e-4));
        REQUIRE(outputs[2][i] == 0);
        REQUIRE(outputs[4][i] == input[i - 47]);
    }
}

TEST_CASE_FIXTURE(Fixture, "a node can be inserted into a connection and removed")
{
    AudioGraph graph;
    graph.connect("input", "output.main");
    graph.addNode("a", "test.gain0");
    CHECK(graph.insertBetween("input", "output.main", "a"));
    CHECK(graph.connections() == std::vector<GraphConnection>{{"input", "a"}, {"a", "output.main"}});
    CHECK(graph.removeNode("a"));
    CHECK(graph.connections().empty());
    CHECK_FALSE(graph.removeNode("a"));
}

TEST_SUITE_END();

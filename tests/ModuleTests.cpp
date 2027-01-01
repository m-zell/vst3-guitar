// What every module has to fulfil, and the proof that the framework needs no changes for a new one.
#include "TestHelpers.h"
#include "doctest.h"
#include "gtr/Engine.h"
#include "gtr/graph/GraphEditing.h"
#include "gtr/graph/PlacementRules.h"

#include <algorithm>
#include <array>
#include <set>

using namespace gtr;
using test::builtinRegistry;

TEST_SUITE_BEGIN("modules");

namespace
{
bool isIdentifier(const std::string& text)
{
    return !text.empty() && text.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos;
}
} // namespace

TEST_CASE("every module describes itself completely")
{
    IRLoader loader;
    std::set<std::string> names;
    for (const auto& info : builtinRegistry().modules())
    {
        CAPTURE(info.typeId);
        const auto dot = info.typeId.find('.');
        REQUIRE(dot != std::string::npos);
        CHECK(isIdentifier(info.typeId.substr(0, dot)));
        CHECK(isIdentifier(info.typeId.substr(dot + 1)));
        CHECK(!info.name.empty());
        CHECK_MESSAGE(names.insert(info.name).second, "two modules look the same in the menu");

        CHECK(info.ampName.empty() == info.powerAmp.empty());
        if (!info.powerAmp.empty())
        {
            CHECK(info.category == ModuleCategory::Preamp);
            const auto* power = builtinRegistry().find(info.powerAmp);
            REQUIRE(power != nullptr);
            CHECK(power->category == ModuleCategory::PowerAmp);
        }

        const auto module = builtinRegistry().create(info.typeId, {loader});
        REQUIRE(module != nullptr);
        CHECK(module->info().typeId == info.typeId);
        std::set<std::string> ids{"bypass"}; // the engine adds this one
        for (const auto& parameter : module->parameters())
        {
            const auto& id = parameter->info().id;
            CAPTURE(id);
            CHECK(isIdentifier(id));
            CHECK_MESSAGE(ids.insert(id).second, "the id is not unique");
            CHECK(!parameter->info().name.empty());
            CHECK(parameter->value() == parameter->info().defaultValue);
        }
        for (const auto& property : module->properties())
        {
            CAPTURE(property.id);
            CHECK(!property.name.empty());
            CHECK((property.activatedBy.empty() || ids.contains(property.activatedBy)));
            CHECK(module->setProperty(property.id, ""));
        }
        CHECK_FALSE(module->setProperty("no such property", "value"));
    }
}

TEST_CASE("the path strip has the parameters that the editor shows on its block")
{
    IRLoader loader;
    const auto strip = builtinRegistry().create(editing::kPathType, {loader});
    REQUIRE(strip != nullptr);
    for (const auto* id : {"level", "pan", "invert", "mute"})
        CHECK(strip->parameters().find(id) != nullptr);
}

TEST_CASE("menus have a fixed order, whatever the order of registration")
{
    const auto make = [](const ModuleContext&) { return nullptr; };
    ModuleRegistry registry;
    registry.add({"effect.b", "B", ModuleCategory::Effect}, make);
    registry.add({"effect.last", "A", ModuleCategory::Effect, 2000}, make);
    registry.add({"effect.a", "A", ModuleCategory::Effect}, make);
    registry.add({"effect.first", "Z", ModuleCategory::Effect, 10}, make);
    std::vector<std::string> order;
    for (const auto& info : registry.modules())
        order.push_back(info.typeId);
    CHECK(order == std::vector<std::string>{"effect.first", "effect.a", "effect.b", "effect.last"});
}

namespace
{

/** A module that the framework has never heard of. */
template <int Kind>
class Stranger final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo()
    {
        static const std::array<ModuleInfo, 4> infos{
            ModuleInfo{"effect.stranger", "Strange Effect", ModuleCategory::Effect},
            ModuleInfo{.typeId = "preamp.stranger",
                       .name = "Strange Preamp",
                       .category = ModuleCategory::Preamp,
                       .ampName = "Strange Amp",
                       .powerAmp = "power.stranger"},
            ModuleInfo{"power.stranger", "Strange Power Amp", ModuleCategory::PowerAmp},
            ModuleInfo{"cab.stranger", "Strange Cabinet", ModuleCategory::Cabinet},
        };
        return infos[Kind];
    }
    explicit Stranger(const ModuleContext&)
        : ModuleBase(moduleInfo()), gain(add(ParameterInfo::continuous("gain", "Gain", 0, 2, 1)))
    {
    }
    void prepare(double, int) override {}
    void process(AudioBuffer& buffer) noexcept override
    {
        for (int channel = 0; channel < kNumChannels; ++channel)
            for (int i = 0; i < buffer.numFrames(); ++i)
                buffer.channel(channel)[i] *= gain.get();
    }
    void reset() noexcept override {}

    [[nodiscard]] std::vector<PropertyInfo> properties() const override { return {{"note", "Note"}}; }
    [[nodiscard]] std::string property(std::string_view) const override { return note; }
    Status setProperty(std::string_view, const std::string& value) override
    {
        note = value;
        return Status::success();
    }

private:
    ParameterRef<float> gain;
    std::string note;
};

} // namespace

TEST_CASE("modules from elsewhere work everywhere without changes to the framework")
{
    ModuleRegistry registry;
    registerBuiltinModules(registry);
    registry.add<Stranger<0>>();
    registry.add<Stranger<1>>();
    registry.add<Stranger<2>>();
    registry.add<Stranger<3>>();
    REQUIRE(registry.rejected().empty());

    // The editor puts them into the signal flow ...
    AudioGraph graph;
    graph.connect(AudioGraph::kInput, AudioGraph::kMainOutput);
    const auto cabinet = editing::insertBefore(graph, AudioGraph::kMainOutput, *registry.find("cab.stranger"));
    CHECK(placement::problemsOf(graph, registry).size() == 1); // no power amp yet
    const auto preamp = editing::insertBefore(graph, cabinet, *registry.find("preamp.stranger"));
    CHECK(editing::completeAmp(graph, registry, preamp) == preamp);
    const auto power = editing::powerAmpOf(graph, registry, preamp);
    REQUIRE(graph.find(power) != nullptr);
    CHECK(graph.find(power)->type == "power.stranger");
    CHECK(placement::problemsOf(graph, registry).empty());

    // ... and knows where they belong
    const auto& effectType = *registry.find("effect.stranger");
    auto wrong = graph;
    CHECK(!editing::insertAfter(wrong, power, effectType).empty());
    CHECK_FALSE(placement::isAllowed(graph, wrong, registry));
    auto looped = graph;
    const auto effect = editing::insertAfter(looped, preamp, effectType);
    CHECK(placement::isAllowed(graph, looped, registry));
    CHECK(editing::effectsLoopOf(looped, registry, preamp) == std::vector<std::string>{effect});

    // The engine plays them and the host reaches their parameters
    Engine engine(registry);
    REQUIRE(engine.setGraph(looped));
    engine.prepare(48000);
    const auto& entries = engine.parameters();
    const auto gain = std::find_if(entries.begin(), entries.end(), [&](const auto& e) { return e.address == effect + "/gain"; });
    REQUIRE(gain != entries.end());
    CHECK(gain->label == "Strange Effect Gain");
    REQUIRE(gain->slot >= 0);
    const auto slot = gain->slot;
    const auto play = [](Engine& player)
    {
        test::Signal left(4800, 0.25f), right = left;
        const float* inputs[]{left.data(), right.data()};
        float* outputs[]{left.data(), right.data()};
        player.process(inputs, 2, outputs, 2, int(left.size()));
        return left.back();
    };
    CHECK(play(engine) == doctest::Approx(0.25f));
    engine.setHostValue(slot, 1.0);
    CHECK(play(engine) == doctest::Approx(0.5f));

    // A project restores them
    REQUIRE(engine.module(effect)->setProperty("note", "mine"));
    Preset loaded;
    REQUIRE(presetFromJson(presetToJson(engine.savePreset()), loaded));
    Engine restored(registry);
    REQUIRE(restored.loadPreset(loaded));
    restored.prepare(48000);
    CHECK(restored.module(effect)->property("note") == "mine");
    CHECK(play(restored) == doctest::Approx(0.5f));
}

TEST_SUITE_END();

#include "../plugin/RoutingLayout.h"
#include "TestHelpers.h"
#include "doctest.h"
#include "gtr/Engine.h"
#include "gtr/graph/GraphEditing.h"
#include "gtr/graph/PlacementRules.h"
#include "gtr/state/RigTemplates.h"

#include <algorithm>
#include <map>
#include <random>
#include <set>

using namespace gtr;
using namespace test;

TEST_SUITE_BEGIN("routing");

namespace
{

const ModuleInfo& type(const char* id)
{
    const auto* info = builtinRegistry().find(id);
    REQUIRE(info != nullptr);
    return *info;
}

/** All connections as "a>b c>d", in their order. */
std::string wiresOf(const AudioGraph& graph)
{
    std::string result;
    for (const auto& connection : graph.connections())
        result += (result.empty() ? "" : " ") + connection.from + ">" + connection.to;
    return result;
}

AudioGraph chain(const std::vector<std::pair<std::string, std::string>>& modules)
{
    AudioGraph graph;
    std::vector<std::string> ids{AudioGraph::kInput};
    for (const auto& [id, typeId] : modules)
    {
        graph.addNode(id, typeId);
        ids.push_back(id);
    }
    ids.emplace_back(AudioGraph::kMainOutput);
    graph.connectChain(ids);
    return graph;
}

/** No two blocks in the same cell, everything flows to the right, no wire runs through a block. */
void checkLayout(const AudioGraph& graph)
{
    const auto layout = RoutingLayout::of(graph);
    CAPTURE(wiresOf(graph));
    CHECK(layout.blocks.size() == graph.nodes().size() + 2);
    std::set<std::pair<int, int>> cells;
    for (const auto& block : layout.blocks)
    {
        CHECK(cells.insert({block.row, block.column}).second);
        CHECK(block.row < layout.rows);
        CHECK(block.column < layout.columns);
    }
    std::map<std::pair<int, int>, std::string> users;
    for (const auto& wire : layout.wires)
    {
        CHECK(wire.fromColumn < wire.toColumn);
        for (int column = wire.fromColumn + 1; column < wire.toColumn; ++column)
        {
            CHECK_FALSE(cells.contains({wire.lane, column}));
            const auto [user, isNew] = users.insert({{wire.lane, column}, wire.connection.from});
            CHECK((isNew || user->second == wire.connection.from));
        }
    }
}

} // namespace

TEST_CASE("a module can be inserted at every kind of place")
{
    auto graph = chain({{"amp", "preamp.american_clean"}});
    CHECK(editing::insertInto(graph, {"input", "amp"}, type("effect.overdrive")) == "overdrive");
    CHECK(wiresOf(graph) == "input>overdrive amp>output.main overdrive>amp");
    CHECK(editing::insertInto(graph, {"input", "amp"}, type("effect.overdrive")).empty()); // no longer connected

    graph = makeDefaultPreset().graph;
    CHECK(editing::insertBefore(graph, "output.main", type("effect.overdrive")) == "overdrive_2");
    CHECK(graph.find("overdrive_2")->label == "Overdrive 2");
    CHECK(wiresOf(graph).find("path_a>overdrive_2 ") != std::string::npos);
    CHECK(wiresOf(graph).find("path_b>overdrive_2 ") != std::string::npos);
    CHECK(wiresOf(graph).find("overdrive_2>output.main") != std::string::npos);

    // Everything behind the input, but not its send
    CHECK(editing::insertAfter(graph, "input", type("effect.chorus")) == "chorus_2");
    CHECK(wiresOf(graph).find("chorus_2>gate ") != std::string::npos);
    CHECK(wiresOf(graph).find("input>output.aux3") != std::string::npos);
    CHECK(graph.validate(builtinRegistry()));
}

TEST_CASE("modules of the default rig get their host parameters back")
{
    auto graph = makeDefaultPreset().graph;
    CHECK(editing::remove(graph, "cab_a"));
    CHECK(editing::insertInto(graph, {"power_a", "path_a"}, type("cab.speaker")) == "cab_a");
    CHECK(graph.find("cab_a")->label == "Cabinet A");

    // The id of one type is never given to another one
    CHECK(editing::remove(graph, "preamp_a"));
    CHECK(editing::insertInto(graph, {"distortion", "chorus"}, type("preamp.modern_high_gain")) == "modern_high_gain");
}

TEST_CASE("removing a module closes the gap")
{
    auto graph = makeDefaultPreset().graph;
    CHECK(editing::remove(graph, "distortion")); // the split moves to the overdrive
    for (const auto* target : {"preamp_a", "preamp_b", "path_direct"})
        CHECK(wiresOf(graph).find(std::string("overdrive>") + target) != std::string::npos);

    // The last module of a parallel path takes the path along, otherwise the plain input would become audible
    CHECK(editing::remove(graph, "path_direct"));
    CHECK(wiresOf(graph).find("overdrive>output.main") == std::string::npos);

    CHECK(editing::remove(graph, "path_a")); // with a send
    CHECK(wiresOf(graph).find("cab_a>output.main") != std::string::npos);
    CHECK(wiresOf(graph).find("cab_a>output.aux1") != std::string::npos);
    CHECK_FALSE(editing::remove(graph, "path_a"));

    // Down to nothing. Path A goes first and takes its send along, the send of the last path moves to the input
    while (!graph.nodes().empty())
        CHECK(editing::remove(graph, std::string(graph.nodes().front().id)));
    CHECK(wiresOf(graph) == "input>output.main input>output.aux2 input>output.aux3");
}

TEST_CASE("a module moves together with its send")
{
    auto graph = chain({{"a", "effect.chorus"}, {"b", "effect.flanger"}, {"c", "effect.overdrive"}});
    editing::toggleSend(graph, "a", 2);
    CHECK(editing::moveInto(graph, "a", {"c", "output.main"}));
    CHECK(wiresOf(graph) == "input>b b>c c>a a>output.aux2 a>output.main");
    CHECK_FALSE(editing::moveInto(graph, "a", {"c", "a"})); // is already there
    editing::toggleSend(graph, "a", 2);
    CHECK(wiresOf(graph) == "input>b b>c c>a a>output.main");
}

TEST_CASE("replacing keeps the place, the bypass and a personal label")
{
    auto graph = makeDefaultPreset().graph;
    graph.find("preamp_a")->bypassed = true;
    const auto id = editing::replace(graph, builtinRegistry(), "preamp_a", type("preamp.modern_high_gain"));
    CHECK(id == "modern_high_gain");
    CHECK(graph.find(id)->label == "Preamp A");
    CHECK(graph.find(id)->bypassed);
    CHECK(graph.find("preamp_a") == nullptr);
    CHECK(wiresOf(graph).find("distortion>modern_high_gain modern_high_gain>chorus") != std::string::npos);

    graph = chain({{"chorus_2", "effect.chorus"}});
    graph.find("chorus_2")->label = "Chorus 2";
    CHECK(editing::replace(graph, builtinRegistry(), "chorus_2", type("effect.flanger")) == "flanger");
    CHECK(graph.find("flanger")->label.empty());
}

TEST_CASE("parallel paths can be added, copied and removed")
{
    auto graph = chain({{"drive", "effect.overdrive"}, {"amp", "preamp.american_clean"}, {"cab", "cab.speaker"}});
    CHECK_FALSE(editing::isInParallelPath(graph, "amp"));
    CHECK(editing::addPath(graph, builtinRegistry(), "cab", "drive").empty()); // would be a loop
    CHECK(editing::addPath(graph, builtinRegistry(), "drive", "drive").empty());

    CHECK(editing::addPath(graph, builtinRegistry(), "drive", "output.main") == "path_a");
    CHECK(editing::pathOf(graph, "cab") == std::vector<std::string>{"amp", "cab"});
    CHECK(editing::pathOf(graph, "drive") == std::vector<std::string>{"drive"});
    CHECK(editing::isInParallelPath(graph, "amp"));
    CHECK_FALSE(editing::isInParallelPath(graph, "drive"));

    graph.find("cab")->state.parameters["enclosure"] = 3;
    const auto copy = editing::duplicatePath(graph, builtinRegistry(), "cab");
    const auto path = editing::pathOf(graph, copy);
    REQUIRE(path.size() == 3); // with a path strip, because the original has none
    CHECK(graph.find(path[1])->state.parameters.at("enclosure") == 3);
    CHECK(graph.find(path[2])->type == editing::kPathType);
    CHECK(graph.validate(builtinRegistry()));

    CHECK(editing::removePath(graph, "amp"));
    CHECK(editing::removePath(graph, "path_a"));
    CHECK_FALSE(editing::removePath(graph, copy)); // the last one is no parallel path any more
    CHECK(graph.nodes().size() == 4);

    // Beside a single module of a plain chain
    CHECK(editing::splitBefore(graph, builtinRegistry(), "drive", graph.connections()[1].to) == "path_a");
    CHECK(editing::isInParallelPath(graph, "drive"));
    CHECK_FALSE(editing::canDisconnect(graph, {"input", "drive"}));
}

TEST_CASE("the signal can be split at every connection, also when only one path is left")
{
    // As after removing the paths B and direct from the default rig
    auto single = makeDefaultPreset().graph;
    CHECK(editing::removePath(single, "path_b"));
    CHECK(editing::removePath(single, "path_direct"));
    const auto end = std::string(AudioGraph::kMainOutput);
    CHECK(editing::joinsFor(single, "power_a") == std::vector<std::string>{"power_a", "cab_a", "path_a", end});
    CHECK(editing::joinsFor(single, end) == std::vector<std::string>{end});

    AudioGraph empty;
    empty.connect(AudioGraph::kInput, AudioGraph::kMainOutput);
    for (const auto& graph : {single, empty, makeDefaultPreset().graph})
        for (const auto& connection : graph.connections())
        {
            if (AudioGraph::outputBus(connection.to) > 0)
                continue;
            for (const auto& join : editing::joinsFor(graph, connection.to))
            {
                CAPTURE(connection.from);
                CAPTURE(join);
                auto changed = graph;
                const auto id = editing::addPath(changed, builtinRegistry(), connection.from, join);
                REQUIRE_FALSE(id.empty());
                CHECK(changed.validate(builtinRegistry()));
                CHECK(changed.nodes().size() == graph.nodes().size() + 1);
                checkLayout(changed);
                // The signal can be split again on the new path
                CHECK_FALSE(editing::addPath(changed, builtinRegistry(), id, end).empty());
                // Removing the path brings the old routing back
                changed = graph;
                editing::addPath(changed, builtinRegistry(), connection.from, join);
                CHECK(editing::remove(changed, id));
                CHECK(changed.connections() == graph.connections());
            }
        }

    // Removed module by module, a path takes its send with it
    auto rig = makeDefaultPreset().graph;
    for (const auto& id : editing::pathOf(rig, "path_b"))
        CHECK(editing::remove(rig, id));
    CHECK(wiresOf(rig).find("output.aux2") == std::string::npos);
    CHECK(wiresOf(rig).find("path_a>output.aux1") != std::string::npos);

    // The second path gets the name and the host parameters of the default rig back
    CHECK(editing::splitBefore(single, builtinRegistry(), "preamp_a", end) == "path_b");
    // In front of a sum the new path takes all of its sources
    const auto sum = editing::insertBefore(single, end, type("effect.chorus"));
    const auto both = editing::splitBefore(single, builtinRegistry(), sum, end);
    CHECK(wiresOf(single).find("path_a>" + both) != std::string::npos);
    CHECK(wiresOf(single).find("path_b>" + both) != std::string::npos);
    CHECK(editing::splitBefore(single, builtinRegistry(), "cab_a", "preamp_a").empty()); // would be a loop
}

TEST_CASE("effects can be placed in the loop of an amp")
{
    const auto& registry = builtinRegistry();
    auto graph = chain({{"cab", "cab.speaker"}});
    const auto preamp = editing::insertBefore(graph, "cab", type("preamp.modern_high_gain"));
    CHECK(editing::powerAmpOf(graph, registry, preamp).empty());
    CHECK(editing::completeAmp(graph, registry, preamp) == "preamp_b");
    CHECK(editing::powerAmpOf(graph, registry, preamp) == "power_b");
    CHECK(editing::effectsLoopOf(graph, registry, preamp).empty());

    CHECK(editing::insertInto(graph, {"preamp_b", "power_b"}, type("effect.chorus")) == "chorus");
    CHECK(editing::effectsLoopOf(graph, registry, preamp) == std::vector<std::string>{"chorus"});
    CHECK(editing::loopAround(graph, registry, {"chorus", "power_b"}) == preamp);
    CHECK(editing::loopAround(graph, registry, {"input", "preamp_b"}).empty());
    CHECK(editing::loopAround(graph, registry, {"power_b", "cab"}).empty());
    CHECK_FALSE(editing::isBehindCabinet(graph, registry, "chorus"));
    CHECK(editing::isBehindCabinet(graph, registry, "output.main"));

    // Another amp keeps the loop
    CHECK(editing::replaceAmp(graph, registry, preamp, type("preamp.american_clean")) == "preamp_a");
    CHECK(editing::powerAmpOf(graph, registry, "preamp_a") == "power_a");
    CHECK(editing::effectsLoopOf(graph, registry, "preamp_a") == std::vector<std::string>{"chorus"});
    CHECK(graph.validate(registry));
}

namespace
{

using Rule = placement::Rule;
using Problems = std::vector<placement::Problem>;

Problems problemsOf(const AudioGraph& graph)
{
    return placement::problemsOf(graph, builtinRegistry());
}

} // namespace

TEST_CASE("the built-in rigs follow the placement rules")
{
    CHECK(problemsOf(makeDefaultPreset().graph).empty());
    for (const auto& entry : rigTemplates())
        CHECK(problemsOf(entry.graph).empty());
}

TEST_CASE("every category has its place")
{
    const std::pair<std::string, std::string> pedal{"pedal", "effect.overdrive"}, gate{"gate", "effect.noise_gate"},
        pre{"pre", "preamp.american_clean"}, pre2{"pre2", "preamp.modern_high_gain"}, power{"power", "power.american_clean"},
        power2{"power2", "power.modern_high_gain"}, cab{"cab", "cab.speaker"}, cab2{"cab2", "cab.speaker"},
        path{"path", "utility.path"};

    // In front of the amp, in its loop, behind the speaker
    CHECK(problemsOf(chain({pedal, pre, gate, power, cab})).empty());
    CHECK(problemsOf(chain({pre, power, cab, pedal, path})).empty());
    CHECK(problemsOf(chain({path, pre, gate, power, cab})).empty());
    CHECK(problemsOf(chain({pre, power, path, cab})).empty());
    // Without cabinet or amp: direct recording, a cabinet in the host, a pedal as the preamp
    CHECK(problemsOf(chain({pedal})).empty());
    CHECK(problemsOf(chain({pre, power, pedal})).empty());
    CHECK(problemsOf(chain({pedal, power, cab})).empty());

    CHECK((problemsOf(chain({cab})) == Problems{{"cab", Rule::CabinetWithoutPowerAmp}}));
    CHECK(
        (problemsOf(chain({pre, cab})) == Problems{{"pre", Rule::PreampWithoutPowerAmp}, {"cab", Rule::CabinetWithoutPowerAmp}}));
    CHECK((problemsOf(chain({pre, pedal})) == Problems{{"pre", Rule::PreampWithoutPowerAmp}}));
    CHECK((problemsOf(chain({pre, power, cab, cab2})) == Problems{{"cab2", Rule::CabinetBehindCabinet}}));
    CHECK((problemsOf(chain({pre, power, pedal, path, cab})) == Problems{{"pedal", Rule::EffectAtSpeakerLevel}}));
    CHECK((problemsOf(chain({power, pre, cab})) == Problems{{"pre", Rule::PreampTooLate}}));
    CHECK((problemsOf(chain({pre, pedal, pre2, power})) == Problems{{"pre2", Rule::PreampTooLate}}));
    CHECK((problemsOf(chain({pre, power, power2, cab})) == Problems{{"power2", Rule::PowerAmpTooLate}}));

    // With the cabinet in front of the preamp every one of them is wrong
    CHECK(problemsOf(chain({cab, pre, power})).size() == 3);
}

TEST_CASE("the placement rules look at all parallel paths")
{
    const auto& registry = builtinRegistry();
    const auto rig = makeDefaultPreset().graph;
    // The plain guitar beside an amp may go to the output, but not into the cabinet
    auto graph = rig;
    REQUIRE_FALSE(editing::addPath(graph, registry, "overdrive", "output.main").empty());
    CHECK(problemsOf(graph).empty());
    REQUIRE_FALSE(editing::addPath(graph, registry, "preamp_a", "cab_a").empty());
    CHECK((problemsOf(graph) == Problems{{"cab_a", Rule::CabinetWithoutPowerAmp}}));
    // Two amps into one cabinet, one amp into two cabinets
    graph = rig;
    REQUIRE_FALSE(editing::addPath(graph, registry, "power_b", "cab_a").empty());
    REQUIRE_FALSE(editing::duplicatePath(graph, registry, "cab_a").empty());
    CHECK(problemsOf(graph).empty());
    // A send to an auxiliary output is no part of the signal flow
    graph = rig;
    editing::toggleSend(graph, "preamp_a", 3);
    CHECK(problemsOf(graph).empty());
}

TEST_CASE("a change must not break the placement rules, but may leave or repair what is already wrong")
{
    const auto& registry = builtinRegistry();
    const auto rig = makeDefaultPreset().graph;
    auto changed = rig;
    REQUIRE(editing::moveInto(changed, "cab_a", {"distortion", "preamp_a"}));
    CHECK_FALSE(placement::isAllowed(rig, changed, registry));
    changed = rig;
    REQUIRE(editing::remove(changed, "power_a"));
    CHECK_FALSE(placement::isAllowed(rig, changed, registry)); // the cabinet needs it
    changed = rig;
    REQUIRE(editing::remove(changed, "preamp_a"));
    CHECK(placement::isAllowed(rig, changed, registry));

    // A power amp stays in its path. It can be replaced or go together with the path, as long as another one is left
    CHECK_FALSE(placement::canRemove(rig, registry, "power_a"));
    CHECK(placement::canRemove(rig, registry, "preamp_a"));
    CHECK(placement::canRemove(rig, registry, "cab_a"));
    CHECK_FALSE(placement::canRemove(chain({{"power", "power.american_clean"}}), registry, "power"));
    changed = rig;
    REQUIRE_FALSE(editing::replace(changed, registry, "power_a", type("power.modern_high_gain")).empty());
    CHECK(placement::isAllowed(rig, changed, registry));
    changed = rig;
    REQUIRE(editing::removePath(changed, "path_a"));
    CHECK(placement::isAllowed(rig, changed, registry));
    const auto oneAmp = changed;
    REQUIRE(editing::removePath(changed, "path_b"));
    CHECK_FALSE(placement::isAllowed(oneAmp, changed, registry));
    // A second one in a row, from an older project, can go
    const auto two = chain({{"power", "power.american_clean"}, {"power2", "power.modern_high_gain"}});
    CHECK(placement::canRemove(two, registry, "power2"));
    CHECK_FALSE(placement::canRemove(two, registry, "power"));
    // A new path gets a complete amp, a preamp alone would lack its power amp
    changed = rig;
    REQUIRE_FALSE(editing::insertAfter(changed, "path_direct", type("preamp.american_clean")).empty());
    CHECK_FALSE(placement::isAllowed(rig, changed, registry));
    changed = rig;
    const auto preamp = editing::insertAfter(changed, "path_direct", type("preamp.american_clean"));
    REQUIRE_FALSE(editing::completeAmp(changed, registry, preamp).empty());
    CHECK(placement::isAllowed(rig, changed, registry));

    // From an older project
    const auto old = chain({{"cab", "cab.speaker"}, {"pre", "preamp.american_clean"}, {"power", "power.american_clean"}});
    Engine engine(registry);
    CHECK(engine.setGraph(old));
    changed = old;
    REQUIRE_FALSE(editing::insertBefore(changed, "pre", type("effect.chorus")).empty());
    CHECK(placement::isAllowed(old, changed, registry));
    changed = old;
    REQUIRE_FALSE(editing::replace(changed, registry, "pre", type("preamp.modern_high_gain")).empty());
    CHECK(placement::isAllowed(old, changed, registry));
    // A wrong module may only move to a right place
    changed = old;
    REQUIRE(editing::moveInto(changed, "cab", {"pre", "power"}));
    CHECK(placement::isAllowed(old, changed, registry));
    CHECK_FALSE(placement::isAllowed(old, changed, registry, "cab"));
    changed = old;
    REQUIRE(editing::moveInto(changed, "cab", {"power", "output.main"}));
    CHECK(placement::isAllowed(old, changed, registry, "cab"));
    CHECK(problemsOf(changed).empty());
}

TEST_CASE("the default rig is arranged as in the documentation")
{
    const auto layout = RoutingLayout::of(makeDefaultPreset().graph, {"path_b", "path_direct"});
    CHECK(layout.columns == 11);
    CHECK(layout.rows == 3);
    const auto at = [&](const char* id) { return std::pair{layout.find(id)->row, layout.find(id)->column}; };
    CHECK(at("overdrive") == std::pair{0, 2});
    CHECK(at("preamp_a") == std::pair{0, 4});
    CHECK(at("path_b") == std::pair{1, 8});
    CHECK(at("path_direct") == std::pair{2, 4});
    CHECK(at("chorus") == std::pair{0, 5});
    CHECK(layout.find("cab_a")->audible);
    CHECK_FALSE(layout.find("preamp_b")->audible);

    // A path that starts further left gets its own row instead of appearing to lead into the second amp
    auto split = makeDefaultPreset().graph;
    CHECK(editing::removePath(split, "path_direct"));
    const auto id = editing::addPath(split, builtinRegistry(), "overdrive", "cab_a");
    CHECK(RoutingLayout::of(split).find(id)->row == 2);
}

TEST_CASE("inserting a module leaves the paths in their order")
{
    auto graph = makeDefaultPreset().graph;
    editing::insertInto(graph, {"distortion", "preamp_a"}, type("effect.chorus"));
    const auto layout = RoutingLayout::of(graph);
    CHECK(layout.find("preamp_a")->row == 0);
    CHECK(layout.find("preamp_b")->row == 1);
    CHECK(layout.find("path_direct")->row == 2);
}

TEST_CASE("random editing always leaves a playable and readable routing")
{
    const auto types = builtinRegistry().modules();
    Engine engine(builtinRegistry());
    for (uint32_t seed = 0; seed < 60; ++seed)
    {
        std::mt19937 random(seed);
        const auto pick = [&random](size_t count) { return size_t(random() % count); };
        auto graph = makeDefaultPreset().graph;
        for (int step = 0; step < 40; ++step)
        {
            const auto connection = graph.connections()[pick(graph.connections().size())];
            const auto& newType = types[pick(types.size())];
            const auto isSend = AudioGraph::outputBus(connection.to) > 0;
            const auto id = graph.nodes().empty() ? std::string("input") : graph.nodes()[pick(graph.nodes().size())].id;
            const auto other = graph.nodes().empty() ? std::string("output.main") : graph.nodes()[pick(graph.nodes().size())].id;
            const auto growing = graph.nodes().size() < 16;
            switch (pick(11))
            {
                case 0:
                    if (growing && !isSend)
                        editing::insertInto(graph, connection, newType);
                    break;
                case 1:
                    if (growing)
                        editing::insertBefore(graph, id, newType);
                    break;
                case 2:
                    if (growing)
                        editing::insertAfter(graph, id, newType);
                    break;
                case 3: editing::replace(graph, builtinRegistry(), id, newType); break;
                case 4: editing::remove(graph, id); break;
                case 5:
                    if (!isSend)
                        editing::moveInto(graph, id, connection);
                    break;
                case 6:
                    if (growing)
                        editing::addPath(graph, builtinRegistry(), id, other);
                    break;
                case 7:
                    if (growing)
                        editing::duplicatePath(graph, builtinRegistry(), id);
                    break;
                case 8: editing::removePath(graph, id); break;
                case 9:
                    if (growing)
                        editing::splitBefore(graph, builtinRegistry(), id, other);
                    break;
                default:
                    if (editing::canDisconnect(graph, connection))
                        graph.disconnect(connection.from, connection.to);
            }
            CAPTURE(seed);
            CAPTURE(step);
            const auto status = graph.validate(builtinRegistry());
            REQUIRE_MESSAGE(status, status.error);
            for (const auto& node : graph.nodes())
            {
                CHECK_MESSAGE(editing::reaches(graph, "input", node.id), node.id);
                CHECK_MESSAGE(editing::reaches(graph, node.id, "output.main"), node.id);
            }
            checkLayout(graph);
        }
        const auto status = engine.setGraph(graph);
        CHECK_MESSAGE(status, status.error);
    }
}

TEST_SUITE_END();

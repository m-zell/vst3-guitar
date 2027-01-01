#include "gtr/state/RigTemplates.h"

#include "gtr/state/Preset.h"

#include <map>

namespace gtr
{

namespace
{

using Settings = std::map<std::string, double>;

/** Merges the settings into those of the default rig. */
void change(AudioGraph& graph, const char* nodeId, bool bypassed, const Settings& settings = {})
{
    auto& node = *graph.find(nodeId);
    node.bypassed = bypassed;
    for (const auto& [id, value] : settings)
        node.state.parameters[id] = value;
}

/** The default rig has amplifier A on and amplifier B muted. */
void playAmplifierB(AudioGraph& graph, double levelInDecibels)
{
    change(graph, "path_a", false, {{"mute", 1}});
    change(graph, "path_b", false, {{"mute", 0}, {"level", levelInDecibels}});
}

std::vector<RigTemplate> makeTemplates()
{
    const auto base = makeDefaultPreset().graph;
    std::vector<RigTemplate> result;

    result.push_back({"morning_glass", "Morning Glass", "clear and open", "preamp_a", base});

    auto& ember = result.emplace_back(RigTemplate{"velvet_ember", "Velvet Ember", "warm, breaking up", "preamp_a", base});
    change(ember.graph, "overdrive", false, {{"drive", 3.5}, {"tone", 5}, {"level", 0}});
    change(ember.graph, "preamp_a", false, {{"volume", 5}, {"treble", 5.5}, {"middle", 6.5}, {"bass", 3.5}});
    change(ember.graph, "path_a", false, {{"level", -11.5}});

    auto& anvil = result.emplace_back(RigTemplate{"black_anvil", "Black Anvil", "tight and heavy", "preamp_b", base});
    change(anvil.graph, "preamp_b", false,
           {{"gain", 6.5}, {"bass", 3.5}, {"middle", 7}, {"treble", 6}, {"eq_80", -3}, {"eq_750", 4}});
    playAmplifierB(anvil.graph, -4);

    auto& comet = result.emplace_back(RigTemplate{"comet_trail", "Comet Trail", "singing lead, louder", "preamp_b", base});
    change(comet.graph, "overdrive", false, {{"drive", 1.5}, {"tone", 5.5}, {"level", 3}});
    change(comet.graph, "preamp_b", false,
           {{"gain", 6}, {"bass", 4}, {"middle", 7.5}, {"treble", 5.5}, {"eq_80", -2}, {"eq_750", 3}, {"eq_6600", -2}});
    change(comet.graph, "gate_b", false, {{"release", 90}}); // a little softer behind long notes
    playAmplifierB(comet.graph, -2);
    return result;
}

} // namespace

const std::vector<RigTemplate>& rigTemplates()
{
    static const auto templates = makeTemplates();
    return templates;
}

const RigTemplate* findRigTemplate(std::string_view id)
{
    for (const auto& entry : rigTemplates())
        if (entry.id == id)
            return &entry;
    return nullptr;
}

} // namespace gtr

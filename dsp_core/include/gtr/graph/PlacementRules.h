#pragma once

#include "gtr/graph/AudioGraph.h"

#include <string>
#include <string_view>
#include <vector>

/**
    Which places in the signal flow suit which category of modules.

    The signal changes its nature on its way: guitar level, the level of the effects loop behind a preamp, the output of a
    power amp that only suits a speaker, and the recorded sound behind a cabinet. So:

    - A preamp comes before every power amp and cabinet, and there is only one on each way through the rig. It leads to a power
      amp, but its signal may be taken off in front of it as well.
    - A power amp comes before the cabinet, and there is only one on each way. It works without a preamp. It
      belongs to its path for good: it can be replaced, but only disappears together with the path.
    - Everything that enters a cabinet has passed a power amp, and no other cabinet.
    - Effects can be anywhere but between a power amp and its cabinet.
    - Utilities such as the path strip can be anywhere.

    The engine plays every valid graph, so projects and presets that break a rule sound as they always did. Only editors
    ask for the rules before they change something. A bypassed module counts like an active one.
*/
namespace gtr::placement
{

/** What is wrong with the place of a module. */
enum class Rule
{
    PreampTooLate,          ///< A preamp behind another preamp, a power amp or a cabinet.
    PreampWithoutPowerAmp,  ///< Nothing behind the preamp can drive a speaker.
    PowerAmpTooLate,        ///< A power amp behind another one or a cabinet.
    CabinetBehindCabinet,   ///< The sound has already passed a speaker.
    CabinetWithoutPowerAmp, ///< Part of the signal reaches the cabinet without a power amp.
    EffectAtSpeakerLevel    ///< An effect between a power amp and its cabinet.
};

/** A module at a place that does not suit it. */
struct Problem
{
    std::string node; ///< GraphNode::id.
    Rule rule;        ///< The rule that is broken.
    /** Compares node and rule.
        @return True if both are the same. */
    bool operator==(const Problem&) const = default;
};

/** Finds all modules at places that do not suit them.
    @param graph    The routing to check.
    @param registry Knows the categories. Modules of unknown types are ignored.
    @return In the order of nodes(). Empty if everything is fine. */
std::vector<Problem> problemsOf(const AudioGraph& graph, const ModuleRegistry& registry);

/** Whether a change of the routing respects the rules and leaves a power amp in a rig that had one. Problems that were there
    before do not count, so that an older rig can be edited and repaired step by step.
    @param before   The routing now.
    @param after    The routing after the change.
    @param registry Knows the categories.
    @param placed   Id of a module that the change puts somewhere. It must fit there in any case. Empty if there is none.
    @return False if the editor should refuse the change. */
bool isAllowed(const AudioGraph& before, const AudioGraph& after, const ModuleRegistry& registry, std::string_view placed = {});

/** Whether a single module can be removed. Power amps can not, unless they are at a wrong place.
    @param graph    The routing now.
    @param registry Knows the categories.
    @param id       The module to remove.
    @return False if the editor should refuse it. */
bool canRemove(const AudioGraph& graph, const ModuleRegistry& registry, std::string_view id);

} // namespace gtr::placement

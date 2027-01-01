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

enum class Rule
{
    PreampTooLate,
    PreampWithoutPowerAmp,
    PowerAmpTooLate,
    CabinetBehindCabinet,
    CabinetWithoutPowerAmp,
    EffectAtSpeakerLevel
};

struct Problem
{
    std::string node;
    Rule rule;
    bool operator==(const Problem&) const = default;
};

/** All modules at places that do not suit them, in the order of nodes(). */
std::vector<Problem> problemsOf(const AudioGraph& graph, const ModuleRegistry& registry);

/** Whether a change of the routing respects the rules and leaves a power amp in a rig that had one. Problems that were there
   before do not count, so that an older rig can be edited and repaired step by step. `placed` is a module that the change puts
   somewhere. It must fit there in any case. */
bool isAllowed(const AudioGraph& before, const AudioGraph& after, const ModuleRegistry& registry, std::string_view placed = {});

/** Whether a single module can be removed. Power amps can not, unless they are at a wrong place. */
bool canRemove(const AudioGraph& graph, const ModuleRegistry& registry, std::string_view id);

} // namespace gtr::placement

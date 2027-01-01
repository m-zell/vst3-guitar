#pragma once

#include "gtr/graph/AudioGraph.h"

#include <string>
#include <string_view>
#include <vector>

/**
    Which places in the signal flow suit which category of modules.

    The signal changes its nature on its way: guitar level, the level of the effects loop behind a preamp, the output of a
    power amp that only suits a speaker, and the recorded sound behind a cabinet. So:

    - A preamp comes before every power amp and cabinet, and there is only one on each way through the rig.
    - A power amp comes before the cabinet, and there is only one on each way. It works without a preamp.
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
    PowerAmpTooLate,
    CabinetBehindCabinet,
    CabinetWithoutPowerAmp,
    EffectAtSpeakerLevel
};

struct Problem
{
    std::string node;
    Rule rule;
    std::string text; ///< One sentence for the user, with the names of the modules.
};

/** All modules at places that do not suit them, in the order of nodes(). */
std::vector<Problem> problemsOf(const AudioGraph& graph, const ModuleRegistry& registry);

/** Whether a change of the routing respects the rules. Problems that were there before do not count, so that an older rig can
    be edited and repaired step by step. `placed` is a module that the change puts somewhere. It must fit there in any case. */
Status checkChange(const AudioGraph& before, const AudioGraph& after, const ModuleRegistry& registry,
                   std::string_view placed = {});

/** The rule of a category in a few words, or an empty string if it can be anywhere. */
const char* summaryFor(ModuleCategory category) noexcept;

} // namespace gtr::placement

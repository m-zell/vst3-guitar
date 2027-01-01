#pragma once

#include "gtr/graph/AudioGraph.h"

#include <string>
#include <string_view>
#include <vector>

namespace gtr
{

/** A ready-made sound that is built into the plugin. */
struct RigTemplate
{
    std::string id;          ///< Stable, because projects refer to it.
    std::string name;        ///< Label shown to the user.
    std::string description; ///< The sound in a few words, shown below the name.
    std::string mainNode;    ///< The module whose controls matter most, for example the preamp that is heard.
    AudioGraph graph;        ///< The default rig with the settings of this sound.
};

/** From clean to lead. The first one is the default rig.
    All of them are the default rig with other settings and never with another routing. Engine::setGraph() then only moves
    parameters, so switching while playing leaves no gap, the latency stays the same and automation keeps its slots. They are
    equally loud, except for the lead sound, which stands out by about 3 dB.
    @return The same list for the life of the program. */
const std::vector<RigTemplate>& rigTemplates();

/** Looks up a template.
    @param id RigTemplate::id.
    @return nullptr if there is no such template. */
const RigTemplate* findRigTemplate(std::string_view id);

} // namespace gtr

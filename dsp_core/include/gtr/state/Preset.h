#pragma once

#include "gtr/core/IAudioModule.h"
#include "gtr/core/Status.h"
#include "gtr/graph/AudioGraph.h"

#include <string>
#include <vector>

namespace gtr
{

/** Everything that a project or a preset file stores. */
struct Preset
{
    std::string name;
    ModuleState tuner;
    AudioGraph graph;                   ///< Including the parameters and file paths of every module.
    std::vector<std::string> hostSlots; ///< See HostParameterMap.
};

std::string presetToJson(const Preset& preset);

/** Checks the structure of the text. Whether the modules exist is checked by Engine::loadPreset(). */
Status presetFromJson(const std::string& text, Preset& result);

Status savePresetFile(const std::string& path, const Preset& preset);
Status loadPresetFile(const std::string& path, Preset& result);

/** The rig a new instance starts with. It contains every built-in module:

    input > overdrive > distortion +> amp A > cabinet A > path A +> chorus > flanger > main output
                                   +> amp B > cabinet B > path B +
                                   +> direct path ---------------+

    Path A, path B and the unprocessed input also feed the auxiliary outputs 1 to 3. */
Preset makeDefaultPreset();

} // namespace gtr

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
    std::string rigTemplate = {};       ///< Id of the RigTemplate it started from, only for the display. May be empty.
    bool modified = false;              ///< Changed since the sound was chosen or saved, only for the display.
    ModuleState output = {};            ///< The master output. Older presets have none and get its defaults.
    ModuleState input = {};             ///< The input level, like the master output.
};

std::string presetToJson(const Preset& preset);

/** Checks the structure of the text. Whether the modules exist is checked by Engine::loadPreset(). */
Status presetFromJson(const std::string& text, Preset& result);

Status savePresetFile(const std::string& path, const Preset& preset);
Status loadPresetFile(const std::string& path, Preset& result);

/** The rig a new instance starts with. Chorus and flanger are in the effects loop of amplifier A:

    input > overdrive > distortion +> preamp A > chorus > flanger > power amp A > cabinet A > path A +> main output
                                   +> preamp B > power amp B > cabinet B > path B -------------------+
                                   +> direct path ---------------------------------------------------+

    Path A, path B and the unprocessed input also feed the auxiliary outputs 1 to 3. */
Preset makeDefaultPreset();

/** Parameters that the modules of the default rig got after their host slots had been fixed, see HostParameterMap. */
const std::vector<std::string>& parametersAddedLater();

} // namespace gtr

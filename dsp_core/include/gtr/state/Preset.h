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
    std::string name;                   ///< Label shown to the user.
    ModuleState tuner;                  ///< Parameters of the tuner.
    AudioGraph graph;                   ///< Including the parameters and file paths of every module.
    std::vector<std::string> hostSlots; ///< See HostParameterMap.
    std::string rigTemplate = {};       ///< Id of the RigTemplate it started from, only for the display. May be empty.
    bool modified = false;              ///< Changed since the sound was chosen or saved, only for the display.
    ModuleState output = {};            ///< The master output. Older presets have none and get its defaults.
    ModuleState input = {};             ///< The input level, like the master output.
};

/** Writes a preset as text.
    @param preset Any preset.
    @return JSON in UTF-8. */
std::string presetToJson(const Preset& preset);

/** Reads a preset and checks its structure. Whether the modules exist is checked by Engine::loadPreset().
    @param text   From presetToJson().
    @param result Stays as it was after a failure.
    @return A failure for damaged text and for presets of newer versions. */
Status presetFromJson(const std::string& text, Preset& result);

/** Writes a preset into a file. An existing file is only replaced once the new one is complete.
    @param path   UTF-8 on every system.
    @param preset Any preset.
    @return A failure if the file cannot be written. */
Status savePresetFile(const std::string& path, const Preset& preset);
/** Reads a preset from a file.
    @param path   UTF-8 on every system.
    @param result Stays as it was after a failure.
    @return A failure if the file cannot be read, or as in presetFromJson(). */
Status loadPresetFile(const std::string& path, Preset& result);

/** The rig a new instance starts with. Chorus and flanger are in the effects loop of amplifier A:

    @verbatim
    input > overdrive > distortion +> preamp A > chorus > flanger > power amp A > cabinet A > path A +> main output
                                   +> preamp B > power amp B > cabinet B > path B -------------------+
                                   +> direct path ---------------------------------------------------+
    @endverbatim

    Path A, path B and the unprocessed input also feed the auxiliary outputs 1 to 3.

    This is the content of a new project and not a list of the possible modules. New modules do not need to be here.
    @return A new copy. */
Preset makeDefaultPreset();

/** Parameters that the modules of the default rig got after their host slots had been fixed, see HostParameterMap. Only
    needed when a module of the default rig gets a new parameter. Other modules take free slots by themselves.
    @return Addresses. Only add to the end. */
const std::vector<std::string>& parametersAddedLater();

} // namespace gtr

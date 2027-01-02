#pragma once

#include "gtr/graph/AudioGraph.h"

#include <string>
#include <string_view>
#include <vector>

/**
    Changes to a routing as a user thinks of them: insert, move, replace, remove, add a parallel path.

    All functions work on plain data and leave a graph without loops, dead ends or doubled connections behind. Pass the
    result to Engine::setGraph(). A "send" is a connection to an auxiliary output. It belongs to its module and is not
    part of the main signal flow, so it moves along with the module.

    Functions that return an id return an empty one if the change is not possible, and then leave the graph as it was.
*/
namespace gtr::editing
{

/** Type id of the path strip, the one module that the framework itself relies on. Functions that add a path put it in, and
    the editor shows the values of its parameters "level", "pan", "invert" and "mute" on the block. A module of this type with
    these parameters must therefore be registered. */
inline constexpr const char* kPathType = "utility.path";

/** Adds a module without connections. A module type from the default rig gets the id and label it has there, if they are
    free, because the host knows its parameters by these names.
    @param graph Changes in place, unless the function fails.
    @param type  The module to add.
    @return Id of the new module. */
std::string addModule(AudioGraph& graph, const ModuleInfo& type);

/** Puts a new module into a connection.
    @param graph      Changes in place, unless the function fails.
    @param connection Must exist.
    @param type       The module to add.
    @return Id of the new module. Empty if the change is not possible. */
std::string insertInto(AudioGraph& graph, const GraphConnection& connection, const ModuleInfo& type);
/** Puts a new module in front of everything that enters a place.
    @param graph  Changes in place, unless the function fails.
    @param target A node or the main output.
    @param type   The module to add.
    @return Id of the new module. Empty if the change is not possible. */
std::string insertBefore(AudioGraph& graph, std::string_view target, const ModuleInfo& type);
/** Puts a new module behind everything that leaves a place. Sends stay where they are.
    @param graph  Changes in place, unless the function fails.
    @param source A node or the input.
    @param type   The module to add.
    @return Id of the new module. Empty if the change is not possible. */
std::string insertAfter(AudioGraph& graph, std::string_view source, const ModuleInfo& type);

/** Exchanges a module for one of another type at the same place. The new one starts with its own defaults. A label stays
    unless it describes the old module.
    @param graph    Changes in place, unless the function fails.
    @param registry Knows the module types.
    @param id       The module to replace.
    @param type     The new module.
    @return Id of the new module. Empty if the change is not possible. */
std::string replace(AudioGraph& graph, const ModuleRegistry& registry, std::string_view id, const ModuleInfo& type);

// An amplifier is a preamp and a power amp. Everything between them is in its effects loop.

/** Puts the matching power amp directly behind a preamp. Changes nothing if the module names no ModuleInfo::powerAmp.
    @param graph    Changes in place, unless the function fails.
    @param registry Knows the module types.
    @param preamp   Id of a module that is already in the graph.
    @return Id of the preamp. Empty if there is no such module. */
std::string completeAmp(AudioGraph& graph, const ModuleRegistry& registry, const std::string& preamp);
/** Finds the first power amp behind a preamp, before any cabinet.
    @param graph    The routing.
    @param registry Knows the module types.
    @param preamp   Id of the preamp.
    @return Id of the power amp. Empty if there is none. */
std::string powerAmpOf(const AudioGraph& graph, const ModuleRegistry& registry, std::string_view preamp);
/** Finds the modules in the effects loop of a preamp.
    @param graph    The routing.
    @param registry Knows the module types.
    @param preamp   Id of the preamp.
    @return Ids in the order of nodes(). */
std::vector<std::string> effectsLoopOf(const AudioGraph& graph, const ModuleRegistry& registry, std::string_view preamp);
/** Finds the effects loop in which a connection lies.
    @param graph      The routing.
    @param registry   Knows the module types.
    @param connection Any connection of the graph.
    @return Id of the preamp. Empty if the connection is in no loop. */
std::string loopAround(const AudioGraph& graph, const ModuleRegistry& registry, const GraphConnection& connection);
/** Exchanges a preamp together with its power amp. The effects loop stays.
    @param graph    Changes in place, unless the function fails.
    @param registry Knows the module types.
    @param preamp   Id of the old preamp.
    @param type     The new preamp, which names its power amp.
    @return Id of the new preamp. Empty if the change is not possible. */
std::string replaceAmp(AudioGraph& graph, const ModuleRegistry& registry, std::string_view preamp, const ModuleInfo& type);
/** Whether the signal has already passed a cabinet when it arrives somewhere.
    @param graph    The routing.
    @param registry Knows the module types.
    @param id       A node or an output.
    @return True if a cabinet leads there. */
bool isBehindCabinet(const AudioGraph& graph, const ModuleRegistry& registry, std::string_view id);

/** Removes a module and closes the gap. If it was the last one of a parallel path, the path disappears instead of becoming an
    unprocessed connection.
    @param graph Changes in place, unless the function fails.
    @param id    The module to remove.
    @return False if there is no such module. */
bool remove(AudioGraph& graph, std::string_view id);

/** Takes a module out, closes the gap and puts it into another connection.
    @param graph      Changes in place, unless the function fails.
    @param id         The module to move.
    @param connection The new place. It must not begin or end at the module.
    @return False if the change is not possible. */
bool moveInto(AudioGraph& graph, std::string_view id, const GraphConnection& connection);

/** Whether the signal of one place arrives at another.
    @param graph The routing.
    @param from  A node or the input.
    @param to    A node or an output.
    @return True also if both are the same. */
bool reaches(const AudioGraph& graph, std::string_view from, std::string_view to);

/** Whether addPath() is possible. A path must not lead back to where it came from.
    @param graph The routing.
    @param from  A node or the input.
    @param to    A node or the main output.
    @return True if a path can connect both. */
bool canAddPath(const AudioGraph& graph, std::string_view from, std::string_view to);
/** Adds a parallel path with a path strip in it.
    @param graph    Changes in place, unless the function fails.
    @param registry Knows the module types.
    @param from     A node or the input.
    @param to       A node or the main output.
    @return Id of the path strip. Empty if the change is not possible. */
std::string addPath(AudioGraph& graph, const ModuleRegistry& registry, const std::string& from, const std::string& to);
/** Like addPath(), but the path takes everything that enters a module, which may be a sum.
    @param graph    Changes in place, unless the function fails.
    @param registry Knows the module types.
    @param id       The module in front of which the path starts.
    @param to       A node or the main output.
    @return Id of the path strip. Empty if the change is not possible. */
std::string splitBefore(AudioGraph& graph, const ModuleRegistry& registry, std::string_view id, const std::string& to);
/** Finds the places where a path can end that starts in front of a module.
    @param graph The routing.
    @param id    The module.
    @return Modules in the order of the signal, then the main output. The path ends in front of them. */
std::vector<std::string> joinsFor(const AudioGraph& graph, std::string_view id);

/** The modules between the split in front of a module and the sum behind it.
    @param graph The routing.
    @param id    The module.
    @return Ids in the order of the signal. Only `id` itself if it is not in a parallel path. */
std::vector<std::string> pathOf(const AudioGraph& graph, std::string_view id);
/** Whether there is another way around the path of a module.
    @param graph The routing.
    @param id    The module.
    @return True if removePath() is possible. */
bool isInParallelPath(const AudioGraph& graph, std::string_view id);

/** Adds a copy of pathOf() with all settings next to it.
    @param graph    Changes in place, unless the function fails.
    @param registry Knows the module types.
    @param id       Any module of the path.
    @return Id of the first copied module. Empty if the change is not possible. */
std::string duplicatePath(AudioGraph& graph, const ModuleRegistry& registry, std::string_view id);
/** Removes all modules of pathOf().
    @param graph Changes in place, unless the function fails.
    @param id    Any module of the path.
    @return False if the module is not in a parallel path. */
bool removePath(AudioGraph& graph, std::string_view id);

/** Whether a connection can go. Its source must still lead somewhere else and its target receive something else.
    @param graph      The routing.
    @param connection Any connection of the graph.
    @return True if AudioGraph::disconnect() leaves no dead end behind. */
bool canDisconnect(const AudioGraph& graph, const GraphConnection& connection);

/** Switches a send on or off.
    @param graph Changes in place, unless the function fails.
    @param from  A node or the input.
    @param bus   Auxiliary output, counted from 1. */
void toggleSend(AudioGraph& graph, const std::string& from, int bus);

} // namespace gtr::editing

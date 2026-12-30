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

inline constexpr const char* kPathType = "utility.path";

/** Adds a module without connections and returns its id. A module type from the default rig gets the id and label it has
    there, if they are free, because the host knows its parameters by these names. */
std::string addModule(AudioGraph& graph, const ModuleInfo& type);

/** Puts a new module into a connection. */
std::string insertInto(AudioGraph& graph, const GraphConnection& connection, const ModuleInfo& type);
/** Puts a new module in front of everything that enters `target`, which is a node or the main output. */
std::string insertBefore(AudioGraph& graph, std::string_view target, const ModuleInfo& type);
/** Puts a new module behind everything that leaves `source`, which is a node or the input. */
std::string insertAfter(AudioGraph& graph, std::string_view source, const ModuleInfo& type);

/** Exchanges a module for one of another type at the same place. The new one starts with its own defaults. A label stays
    unless it describes the old module. */
std::string replace(AudioGraph& graph, const ModuleRegistry& registry, std::string_view id, const ModuleInfo& type);

// An amplifier is a preamp and a power amp. Everything between them is in its effects loop.

/** Puts the matching power amp directly behind a preamp and returns the id of the preamp. Does nothing if the module is
    not a preamp. */
std::string completeAmp(AudioGraph& graph, const ModuleRegistry& registry, const std::string& preamp);
/** The first power amp behind a preamp, before any cabinet. Empty if there is none. */
std::string powerAmpOf(const AudioGraph& graph, const ModuleRegistry& registry, std::string_view preamp);
/** The modules in the effects loop of a preamp. */
std::vector<std::string> effectsLoopOf(const AudioGraph& graph, const ModuleRegistry& registry, std::string_view preamp);
/** The preamp in whose effects loop a connection lies, or an empty string. */
std::string loopAround(const AudioGraph& graph, const ModuleRegistry& registry, const GraphConnection& connection);
/** Exchanges a preamp together with its power amp. The effects loop stays. */
std::string replaceAmp(AudioGraph& graph, const ModuleRegistry& registry, std::string_view preamp, const ModuleInfo& type);
/** Whether the signal has already passed a cabinet when it arrives at a module or output. */
bool isBehindCabinet(const AudioGraph& graph, const ModuleRegistry& registry, std::string_view id);

/** Removes a module and closes the gap. If it was the last one of a parallel path, the path disappears instead of
    becoming an unprocessed connection. */
bool remove(AudioGraph& graph, std::string_view id);

/** Takes a module out, closes the gap and puts it into another connection. */
bool moveInto(AudioGraph& graph, std::string_view id, const GraphConnection& connection);

/** Whether the signal of `from` arrives at `to`. True if both are the same. */
bool reaches(const AudioGraph& graph, std::string_view from, std::string_view to);

/** Adds a parallel path from one place to another with a path strip in it. */
bool canAddPath(const AudioGraph& graph, std::string_view from, std::string_view to);
std::string addPath(AudioGraph& graph, const ModuleRegistry& registry, const std::string& from, const std::string& to);
/** The same, but the path takes everything that enters `id`, which may be a sum. */
std::string splitBefore(AudioGraph& graph, const ModuleRegistry& registry, std::string_view id, const std::string& to);
/** The modules and the main output in front of which a path can end that starts before `id`, in the order of the signal. */
std::vector<std::string> joinsFor(const AudioGraph& graph, std::string_view id);

/** The modules between the split in front of `id` and the sum behind it. Only `id` itself if it is not in a parallel
    path. */
std::vector<std::string> pathOf(const AudioGraph& graph, std::string_view id);
bool isInParallelPath(const AudioGraph& graph, std::string_view id);

/** Adds a copy of pathOf(id) with all settings next to it. Returns the id of the first module. */
std::string duplicatePath(AudioGraph& graph, const ModuleRegistry& registry, std::string_view id);
/** Only if isInParallelPath(). */
bool removePath(AudioGraph& graph, std::string_view id);

/** A connection can go if its source still leads somewhere else and its target still receives something else. */
bool canDisconnect(const AudioGraph& graph, const GraphConnection& connection);

/** Switches a send on or off. `bus` counts from 1. */
void toggleSend(AudioGraph& graph, const std::string& from, int bus);

} // namespace gtr::editing

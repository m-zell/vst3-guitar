#pragma once

#include <string>
#include <vector>

namespace gtr
{

/**
    Connects the fixed list of parameters that a plugin host sees with the parameters of a graph that can change.

    Hosts store automation by position in that list. Every parameter therefore keeps its slot for as long as possible:
    presets save the assignment, and a slot whose module was removed stays reserved until no unused slot is left.
    Pinned slots never change their meaning at all, so the plugin can give them proper names and ranges.
*/
class HostParameterMap
{
public:
    /** The Engine adds two more slots behind these. */
    static constexpr int kNumSlots = 158;

    HostParameterMap() : slots(size_t(kNumSlots)) {}

    /** Gives every address a slot and returns them in the same order, -1 for those that found none. */
    std::vector<int> assign(const std::vector<std::string>& addresses);

    /** Fixes all slots up to the last one in use. */
    void pin();
    [[nodiscard]] int numPinned() const noexcept { return pinned; }

    /** Replaces everything behind the pinned slots with a saved assignment. Duplicate entries are dropped. */
    void restore(const std::vector<std::string>& saved);

    /** The assignment without the empty slots at its end. */
    [[nodiscard]] std::vector<std::string> save() const;

private:
    std::vector<std::string> slots; ///< Addresses such as "preamp_a/treble", empty if never used.
    int pinned = 0;
};

} // namespace gtr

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

    The pinned slots at the start belong to the first version of the default rig. Parameters that its modules got later
    are pinned at the end, from the last slot downwards, because in between they would move all others.
*/
class HostParameterMap
{
public:
    /** The Engine adds two more slots behind these. */
    static constexpr int kNumSlots = 158;

    /** Starts with empty slots, except for those at the end.
        @param addedLater The addresses of the parameters that are pinned at the end. More may be added behind them, never in
            between. */
    explicit HostParameterMap(const std::vector<std::string>& addedLater = {});

    /** Gives every address a slot. Known addresses keep theirs.
        @param addresses All parameters that exist now.
        @return Slots in the same order, -1 for addresses that found none. */
    std::vector<int> assign(const std::vector<std::string>& addresses);

    /** Fixes all slots at the start up to the last one in use. */
    void pin();
    /** Whether a slot never changes its meaning.
        @param slot Any number.
        @return False also for slots outside of the map. */
    [[nodiscard]] bool isPinned(int slot) const noexcept
    {
        return slot >= 0 && slot < kNumSlots && (slot < pinned || slot >= end);
    }

    /** Replaces everything between the pinned slots with a saved assignment.
        @param saved From save(). Duplicate entries are dropped. */
    void restore(const std::vector<std::string>& saved);

    /** The assignment for a project or preset.
        @return Addresses by slot, without the slots that are pinned at the end and the empty ones in front of them. */
    [[nodiscard]] std::vector<std::string> save() const;

private:
    std::vector<std::string> slots; ///< Addresses such as "preamp_a/treble", empty if never used.
    int pinned = 0;                 ///< Number of pinned slots at the start.
    int end = kNumSlots;            ///< The first slot that is pinned at the end.
};

} // namespace gtr

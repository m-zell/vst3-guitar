#include "gtr/state/HostParameterMap.h"

#include <algorithm>
#include <set>

namespace gtr
{

HostParameterMap::HostParameterMap(const std::vector<std::string>& addedLater)
    : slots(size_t(kNumSlots)), end(kNumSlots - int(addedLater.size()))
{
    std::copy(addedLater.rbegin(), addedLater.rend(), slots.begin() + end);
}

void HostParameterMap::pin()
{
    pinned = int(save().size());
}

void HostParameterMap::restore(const std::vector<std::string>& saved)
{
    std::set<std::string> seen(slots.begin(), slots.begin() + pinned);
    seen.insert(slots.begin() + end, slots.end());
    for (auto i = size_t(pinned); i < size_t(end); ++i)
        slots[i] = i < saved.size() && !saved[i].empty() && seen.insert(saved[i]).second ? saved[i] : std::string();
}

std::vector<int> HostParameterMap::assign(const std::vector<std::string>& addresses)
{
    const std::set<std::string> wanted(addresses.begin(), addresses.end());
    const auto indexOf = [&](auto&& matches, int first, int last)
    {
        const auto found = std::find_if(slots.begin() + first, slots.begin() + last, matches);
        return found == slots.begin() + last ? -1 : int(found - slots.begin());
    };

    std::vector<int> result;
    for (const auto& address : addresses)
    {
        auto slot = indexOf([&](const std::string& s) { return s == address; }, 0, kNumSlots);
        if (slot < 0)
            slot = indexOf([](const std::string& s) { return s.empty(); }, pinned, end);
        if (slot < 0)
            slot = indexOf([&](const std::string& s) { return !wanted.contains(s); }, pinned, end);
        if (slot >= 0)
            slots[size_t(slot)] = address;
        result.push_back(slot);
    }
    return result;
}

std::vector<std::string> HostParameterMap::save() const
{
    auto last = slots.begin() + end;
    while (last != slots.begin() && (last - 1)->empty())
        --last;
    return {slots.begin(), last};
}

} // namespace gtr

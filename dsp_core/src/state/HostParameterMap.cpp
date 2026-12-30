#include "gtr/state/HostParameterMap.h"

#include <algorithm>
#include <set>

namespace gtr
{

void HostParameterMap::pin()
{
    pinned = int(save().size());
}

void HostParameterMap::restore(const std::vector<std::string>& saved)
{
    std::set<std::string> seen(slots.begin(), slots.begin() + pinned);
    for (auto i = size_t(pinned); i < slots.size(); ++i)
        slots[i] = i < saved.size() && !saved[i].empty() && seen.insert(saved[i]).second ? saved[i] : std::string();
}

std::vector<int> HostParameterMap::assign(const std::vector<std::string>& addresses)
{
    const std::set<std::string> wanted(addresses.begin(), addresses.end());
    const auto indexOf = [&](auto&& matches, int first = 0)
    {
        const auto found = std::find_if(slots.begin() + first, slots.end(), matches);
        return found == slots.end() ? -1 : int(found - slots.begin());
    };

    std::vector<int> result;
    for (const auto& address : addresses)
    {
        auto slot = indexOf([&](const std::string& s) { return s == address; });
        if (slot < 0)
            slot = indexOf([](const std::string& s) { return s.empty(); });
        if (slot < 0)
            slot = indexOf([&](const std::string& s) { return !wanted.contains(s); }, pinned);
        if (slot >= 0)
            slots[size_t(slot)] = address;
        result.push_back(slot);
    }
    return result;
}

std::vector<std::string> HostParameterMap::save() const
{
    auto end = slots.end();
    while (end != slots.begin() && (end - 1)->empty())
        --end;
    return {slots.begin(), end};
}

} // namespace gtr

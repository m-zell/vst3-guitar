#include "gtr/core/ModuleRegistry.h"

namespace gtr
{

bool ModuleRegistry::add(ModuleInfo info, Factory factory)
{
    if (info.typeId.empty() || !factory || find(info.typeId) != nullptr)
        return false;
    entries.push_back({std::move(info), std::move(factory)});
    return true;
}

std::unique_ptr<IAudioModule> ModuleRegistry::create(std::string_view typeId, const ModuleContext& context) const
{
    for (const auto& entry : entries)
        if (entry.info.typeId == typeId)
            return entry.factory(context);
    return nullptr;
}

const ModuleInfo* ModuleRegistry::find(std::string_view typeId) const noexcept
{
    for (const auto& entry : entries)
        if (entry.info.typeId == typeId)
            return &entry.info;
    return nullptr;
}

std::vector<ModuleInfo> ModuleRegistry::modules() const
{
    std::vector<ModuleInfo> result;
    for (const auto& entry : entries)
        result.push_back(entry.info);
    return result;
}

} // namespace gtr

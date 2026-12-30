#pragma once

#include "gtr/core/IAudioModule.h"

#include <functional>
#include <memory>
#include <string_view>
#include <vector>

namespace gtr
{

/**
    Knows every module type and creates instances from their type ids.

    The routing engine, the presets and the editor only talk to the registry, so none of them changes when a module
    is added. Registration is an explicit call instead of a static object, because linkers drop unreferenced objects
    from static libraries and the order of static constructors is undefined.
*/
class ModuleRegistry
{
public:
    using Factory = std::function<std::unique_ptr<IAudioModule>(const ModuleContext&)>;

    /** Returns false if the type id is empty or already taken. */
    bool add(ModuleInfo info, Factory factory);

    /** Shortcut for classes that offer `static const ModuleInfo& moduleInfo()` and a constructor that takes a
        ModuleContext. */
    template <typename Module>
    bool add()
    {
        return add(Module::moduleInfo(), [](const ModuleContext& context) { return std::make_unique<Module>(context); });
    }

    /** Returns nullptr if the type is unknown. */
    [[nodiscard]] std::unique_ptr<IAudioModule> create(std::string_view typeId, const ModuleContext& context) const;

    [[nodiscard]] const ModuleInfo* find(std::string_view typeId) const noexcept;
    [[nodiscard]] std::vector<ModuleInfo> modules() const;

private:
    struct Entry
    {
        ModuleInfo info;
        Factory factory;
    };

    std::vector<Entry> entries;
};

/** Adds all modules that ship with this repository. */
void registerBuiltinModules(ModuleRegistry& registry);

} // namespace gtr

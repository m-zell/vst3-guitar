#pragma once

#include "gtr/core/IAudioModule.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace gtr
{

/**
    Knows every module type and creates instances from their type ids.

    The routing engine, the presets and the editor only talk to the registry, so none of them changes when a module
    is added. It is filled once at the start and only read afterwards, from any number of threads.

    The modules of this repository get here by themselves, see registerBuiltinModules(). Others, for example from a
    library of their own, are added with add() before the registry goes to the Engine.
*/
class ModuleRegistry
{
public:
    /** Creates a module on the main thread. May throw, which the Engine reports as a failure. */
    using Factory = std::function<std::unique_ptr<IAudioModule>(const ModuleContext&)>;

    /** Adds a type of module.
        @param info    Describes the type. The instances must return the same from IAudioModule::info().
        @param factory Creates an instance.
        @return False if the type id is empty or already taken. The first module keeps the id, see also rejected(). */
    bool add(ModuleInfo info, Factory factory);

    /** Shortcut for classes that offer `static const ModuleInfo& moduleInfo()` and a constructor that takes a
        ModuleContext.
        @tparam Module Usually derived from ModuleBase.
        @return As the other overload. */
    template <typename Module>
    bool add()
    {
        return add(Module::moduleInfo(), [](const ModuleContext& context) { return std::make_unique<Module>(context); });
    }

    /** Creates an instance.
        @param typeId  ModuleInfo::typeId of the wanted type.
        @param context Must outlive the instance.
        @return nullptr if the type is unknown. */
    [[nodiscard]] std::unique_ptr<IAudioModule> create(std::string_view typeId, const ModuleContext& context) const;

    /** Looks up a type.
        @param typeId ModuleInfo::typeId of the wanted type.
        @return nullptr if the type is unknown. Valid until the next add(). */
    [[nodiscard]] const ModuleInfo* find(std::string_view typeId) const noexcept;

    /** All types for a menu.
        @return Sorted by ModuleInfo::menuPosition, then by name. Does not depend on the order of registration. */
    [[nodiscard]] std::vector<ModuleInfo> modules() const;

    /** The type ids that add() has refused. Two modules with the same id are a mistake in the program that would otherwise
        only show as a missing entry in a menu, so the tests check that this is empty.
        @return One entry for each refusal. */
    [[nodiscard]] const std::vector<std::string>& rejected() const noexcept { return rejectedIds; }

private:
    struct Entry
    {
        ModuleInfo info;
        Factory factory;
    };

    std::vector<Entry> entries;
    std::vector<std::string> rejectedIds;
};

/**
    Adds all modules that ship with this repository.

    There is no list to maintain: the build writes this function from the files in `dsp_core/src/modules`. Every
    `Name.cpp` there defines `void registerName(ModuleRegistry&)`, which adds the modules of that file. These are ordinary
    function calls. Static objects that register themselves would be dropped by linkers without a warning.

    @param registry Receives the modules.
*/
void registerBuiltinModules(ModuleRegistry& registry);

} // namespace gtr

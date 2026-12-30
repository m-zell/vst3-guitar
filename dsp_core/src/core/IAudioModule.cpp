#include "gtr/core/IAudioModule.h"

namespace gtr
{

Status IAudioModule::setProperty(std::string_view id, const std::string&)
{
    return Status::failure("Unknown property \"" + std::string(id) + "\"");
}

ModuleState IAudioModule::saveState() const
{
    ModuleState state;
    for (const auto& parameter : parameters())
        state.parameters[parameter->info().id] = parameter->value();
    for (const auto& description : properties())
        state.properties[description.id] = property(description.id);
    return state;
}

Status IAudioModule::loadState(const ModuleState& state)
{
    for (const auto& parameter : parameters())
    {
        const auto saved = state.parameters.find(parameter->info().id);
        parameter->setValue(saved != state.parameters.end() ? saved->second : parameter->info().defaultValue);
    }

    auto result = Status::success();
    for (const auto& description : properties())
    {
        const auto saved = state.properties.find(description.id);
        auto status = setProperty(description.id, saved != state.properties.end() ? saved->second : std::string());
        if (!status)
            result = std::move(status);
    }
    return result;
}

} // namespace gtr

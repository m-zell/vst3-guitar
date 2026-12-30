#include "gtr/core/Parameter.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>

namespace gtr
{

ParameterInfo ParameterInfo::continuous(std::string id, std::string name, float minimum, float maximum, float defaultValue,
                                        std::string unit, ParameterScale scale)
{
    assert(minimum < maximum && (scale == ParameterScale::Linear || minimum > 0));
    ParameterInfo info;
    info.id = std::move(id);
    info.name = std::move(name);
    info.unit = std::move(unit);
    info.minimum = minimum;
    info.maximum = maximum;
    info.defaultValue = defaultValue;
    info.scale = scale;
    return info;
}

ParameterInfo ParameterInfo::toggle(std::string id, std::string name, bool defaultValue)
{
    ParameterInfo info;
    info.id = std::move(id);
    info.name = std::move(name);
    info.kind = ParameterKind::Toggle;
    info.defaultValue = defaultValue ? 1.0f : 0.0f;
    return info;
}

ParameterInfo ParameterInfo::choice(std::string id, std::string name, std::vector<std::string> choices, int defaultIndex)
{
    assert(choices.size() >= 2);
    ParameterInfo info;
    info.id = std::move(id);
    info.name = std::move(name);
    info.kind = ParameterKind::Choice;
    info.maximum = float(choices.size() - 1);
    info.defaultValue = float(defaultIndex);
    info.choices = std::move(choices);
    return info;
}

float ParameterInfo::clamp(double value) const noexcept
{
    if (kind != ParameterKind::Continuous)
        value = std::round(value);
    return float(std::clamp(value, double(minimum), double(maximum)));
}

double ParameterInfo::toNormalized(double value) const noexcept
{
    value = std::clamp(value, double(minimum), double(maximum));
    if (scale == ParameterScale::Logarithmic)
        return std::log(value / minimum) / std::log(double(maximum) / minimum);
    return (value - minimum) / (double(maximum) - minimum);
}

float ParameterInfo::fromNormalized(double normalized) const noexcept
{
    normalized = std::clamp(normalized, 0.0, 1.0);
    if (scale == ParameterScale::Logarithmic)
        return clamp(minimum * std::pow(double(maximum) / minimum, normalized));
    return clamp(minimum + normalized * (double(maximum) - minimum));
}

std::string ParameterInfo::format(double value) const
{
    const auto plain = clamp(value);
    if (kind == ParameterKind::Toggle)
        return plain >= 0.5f ? "On" : "Off";
    if (kind == ParameterKind::Choice)
        return choices[size_t(plain)];

    const auto decimals = kind == ParameterKind::Integer ? 0 : maximum - minimum >= 100 ? 0 : maximum - minimum > 2 ? 1 : 2;
    const auto scaling = std::pow(10.0, decimals);
    char text[48];
    std::snprintf(text, sizeof text, "%.*f", decimals, std::round(double(plain) * scaling) / scaling + 0.0); // never "-0.0"
    return unit.empty() ? text : std::string(text) + " " + unit;
}

Parameter::Parameter(ParameterInfo parameterInfo)
    : description(std::move(parameterInfo)), current(description.clamp(description.defaultValue))
{
}

void Parameter::setValue(double newValue) noexcept
{
    if (std::isfinite(newValue))
        current.store(description.clamp(newValue), std::memory_order_relaxed);
}

void Parameter::setNormalized(double normalizedValue) noexcept
{
    if (std::isfinite(normalizedValue))
        current.store(description.fromNormalized(normalizedValue), std::memory_order_relaxed);
}

Parameter& ParameterSet::add(ParameterInfo info)
{
    assert(!info.id.empty() && find(info.id) == nullptr);
    return *items.emplace_back(std::make_unique<Parameter>(std::move(info)));
}

Parameter* ParameterSet::find(std::string_view id) const noexcept
{
    const auto found = std::find_if(items.begin(), items.end(), [id](const auto& p) { return p->info().id == id; });
    return found == items.end() ? nullptr : found->get();
}

} // namespace gtr

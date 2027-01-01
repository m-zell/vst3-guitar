#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace gtr
{

/** What kind of value a parameter has. The editor chooses the control from it. */
enum class ParameterKind
{
    Continuous, ///< Any value in the range. A knob.
    Integer,    ///< Whole numbers. A knob with steps.
    Toggle,     ///< Off (0) or on (1). A switch.
    Choice      ///< Index into ParameterInfo::choices. A list.
};

/** How a normalized host value between 0 and 1 maps to the range of the parameter. */
enum class ParameterScale
{
    Linear,     ///< Equal distances.
    Logarithmic ///< Equal ratios, for frequencies and times. The minimum must be above 0.
};

/** Immutable description of a parameter. Hosts, editors and presets need nothing else to handle a module. */
struct ParameterInfo
{
    /** Stable identifier used in presets and automation, unique within the module. Never change it after a release. Must not
        contain "/", which separates it from the node in an address. "bypass" belongs to the engine. */
    std::string id;
    std::string name;                               ///< Label shown to the user.
    std::string unit;                               ///< For example "dB". Empty if there is none.
    ParameterKind kind = ParameterKind::Continuous; ///< Use one of the functions below, which fill in matching ranges.
    float minimum = 0.0f;                           ///< Lowest value, in the unit of the parameter.
    float maximum = 1.0f;                           ///< Highest value.
    float defaultValue = 0.0f;                      ///< For a new module, and for a preset that does not know the parameter.
    ParameterScale scale = ParameterScale::Linear;  ///< Only for ParameterKind::Continuous.
    std::vector<std::string> choices;               ///< Only for ParameterKind::Choice.
    bool automatable = true;                        ///< Whether the host may record and play changes.

    /** Describes a knob.
        @param id           Stable identifier, unique within the module.
        @param name         Label shown to the user.
        @param minimum      Lowest value.
        @param maximum      Highest value.
        @param defaultValue Value of a new module.
        @param unit         For example "dB". Empty if there is none.
        @param scale        How the range is spread over the knob.
        @return The description for ModuleBase::add(). */
    static ParameterInfo continuous(std::string id, std::string name, float minimum, float maximum, float defaultValue,
                                    std::string unit = {}, ParameterScale scale = ParameterScale::Linear);
    /** Describes a switch.
        @param id           Stable identifier, unique within the module.
        @param name         Label shown to the user.
        @param defaultValue State of a new module.
        @return The description for ModuleBase::add(). */
    static ParameterInfo toggle(std::string id, std::string name, bool defaultValue);
    /** Describes a list.
        @param id           Stable identifier, unique within the module.
        @param name         Label shown to the user.
        @param choices      At least two labels. Presets store the index, so only add new ones at the end.
        @param defaultIndex Choice of a new module, counted from 0.
        @return The description for ModuleBase::add(). */
    static ParameterInfo choice(std::string id, std::string name, std::vector<std::string> choices, int defaultIndex);

    /** Limits a value to the range and rounds it, unless the parameter is continuous.
        @param value In the unit of the parameter.
        @return The nearest possible value. */
    [[nodiscard]] float clamp(double value) const noexcept;
    /** The way to the host.
        @param value In the unit of the parameter.
        @return Position in the range from 0 to 1, according to the scale. */
    [[nodiscard]] double toNormalized(double value) const noexcept;
    /** The way back from the host.
        @param normalized Position in the range from 0 to 1.
        @return A possible value in the unit of the parameter. */
    [[nodiscard]] float fromNormalized(double normalized) const noexcept;
    /** The value as text.
        @param value In the unit of the parameter.
        @return For example "-3.0 dB", "On" or the label of a choice. */
    [[nodiscard]] std::string format(double value) const;
};

/**
    One value that any thread may read or write without locks.

    Writers are the host, the editor and presets. The reader is the audio thread, which picks the value up at the
    start of its next block and smooths it where a jump would be audible. The object never moves in memory, so a
    pointer to it stays valid as long as its module exists.
*/
class Parameter
{
public:
    /** Starts with the default value.
        @param parameterInfo Is kept as it is for the life of the parameter. */
    explicit Parameter(ParameterInfo parameterInfo);
    Parameter(const Parameter&) = delete;
    Parameter& operator=(const Parameter&) = delete;

    /** The description of the parameter.
        @return Valid as long as the parameter. */
    [[nodiscard]] const ParameterInfo& info() const noexcept { return description; }
    /** The current value.
        @return In the unit of the parameter, always within its range. */
    [[nodiscard]] float value() const noexcept { return current.load(std::memory_order_relaxed); }
    /** The current value for the host.
        @return Position in the range from 0 to 1. */
    [[nodiscard]] double normalized() const noexcept { return description.toNormalized(value()); }

    /** Changes the value. Clamps it to the range and rounds stepped kinds.
        @param newValue In the unit of the parameter. Ignored if it is not finite. */
    void setValue(double newValue) noexcept;
    /** Changes the value with a number from the host.
        @param normalizedValue Position in the range from 0 to 1. Ignored if it is not finite. */
    void setNormalized(double normalizedValue) noexcept;
    /** Returns to ParameterInfo::defaultValue. */
    void resetToDefault() noexcept { setValue(description.defaultValue); }

private:
    static_assert(std::atomic<float>::is_always_lock_free);

    const ParameterInfo description;
    std::atomic<float> current;
};

/** Type-safe read access for DSP code. Cheap to copy, and safe on the audio thread.
    @tparam Value float, bool, int or an enum that lists the choices in order. */
template <typename Value>
class ParameterRef
{
public:
    /** Usually initialised with the result of ModuleBase::add().
        @param source Must outlive this object. */
    ParameterRef(const Parameter& source) noexcept : parameter(&source) {} // NOLINT: conversion is intended

    /** Reads the current value. It can change between two calls, so read it once per block.
        @return Converted to the type of this reference. */
    [[nodiscard]] Value get() const noexcept
    {
        const auto raw = parameter->value();
        if constexpr (std::is_same_v<Value, bool>)
            return raw >= 0.5f;
        else if constexpr (std::is_floating_point_v<Value>)
            return Value(raw);
        else
            return static_cast<Value>(int(raw + 0.5f));
    }

private:
    const Parameter* parameter;
};

/** The parameters of one module, in the order in which they are shown. Filled once, in the module's constructor. */
class ParameterSet
{
public:
    /** Adds a parameter at the end.
        @param info Its id must be new.
        @return Stays at this address as long as the set exists. */
    Parameter& add(ParameterInfo info);

    /** How many parameters there are.
        @return Constant after the constructor of the module. */
    [[nodiscard]] int size() const noexcept { return int(items.size()); }
    /** Access by position.
        @param index From 0 to size() - 1.
        @return The parameter. */
    [[nodiscard]] Parameter& operator[](int index) const noexcept { return *items[size_t(index)]; }
    /** Access by name.
        @param id ParameterInfo::id.
        @return nullptr if there is no such parameter. */
    [[nodiscard]] Parameter* find(std::string_view id) const noexcept;

    /** For loops over all parameters.
        @return Iterator over pointers to Parameter. */
    [[nodiscard]] auto begin() const noexcept { return items.begin(); }
    /** For loops over all parameters.
        @return The end that belongs to begin(). */
    [[nodiscard]] auto end() const noexcept { return items.end(); }

private:
    std::vector<std::unique_ptr<Parameter>> items;
};

} // namespace gtr

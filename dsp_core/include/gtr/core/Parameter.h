#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace gtr
{

enum class ParameterKind
{
    Continuous,
    Integer,
    Toggle,
    Choice
};

/** How a normalized host value between 0 and 1 maps to the range of the parameter. */
enum class ParameterScale
{
    Linear,
    Logarithmic
};

/** Immutable description of a parameter. Hosts, editors and presets need nothing else to handle a module. */
struct ParameterInfo
{
    std::string id;   ///< Stable identifier used in presets and automation. Never change it after a release.
    std::string name; ///< Label shown to the user.
    std::string unit; ///< For example "dB". Empty if there is none.
    ParameterKind kind = ParameterKind::Continuous;
    float minimum = 0.0f;
    float maximum = 1.0f;
    float defaultValue = 0.0f;
    ParameterScale scale = ParameterScale::Linear;
    std::vector<std::string> choices; ///< Only for ParameterKind::Choice.
    bool automatable = true;

    static ParameterInfo continuous(std::string id, std::string name, float minimum, float maximum, float defaultValue,
                                    std::string unit = {}, ParameterScale scale = ParameterScale::Linear);
    static ParameterInfo toggle(std::string id, std::string name, bool defaultValue);
    static ParameterInfo choice(std::string id, std::string name, std::vector<std::string> choices, int defaultIndex);

    [[nodiscard]] float clamp(double value) const noexcept;
    [[nodiscard]] double toNormalized(double value) const noexcept;
    [[nodiscard]] float fromNormalized(double normalized) const noexcept;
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
    explicit Parameter(ParameterInfo parameterInfo);
    Parameter(const Parameter&) = delete;
    Parameter& operator=(const Parameter&) = delete;

    [[nodiscard]] const ParameterInfo& info() const noexcept { return description; }
    [[nodiscard]] float value() const noexcept { return current.load(std::memory_order_relaxed); }
    [[nodiscard]] double normalized() const noexcept { return description.toNormalized(value()); }

    /** Clamps to the range and rounds stepped kinds. Values that are not finite are ignored. */
    void setValue(double newValue) noexcept;
    void setNormalized(double normalizedValue) noexcept;
    void resetToDefault() noexcept { setValue(description.defaultValue); }

private:
    static_assert(std::atomic<float>::is_always_lock_free);

    const ParameterInfo description;
    std::atomic<float> current;
};

/** Type-safe read access for DSP code: float, bool, int or an enum that lists the choices in order. */
template <typename Value>
class ParameterRef
{
public:
    ParameterRef(const Parameter& source) noexcept : parameter(&source) {} // NOLINT: conversion is intended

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
    Parameter& add(ParameterInfo info);

    [[nodiscard]] int size() const noexcept { return int(items.size()); }
    [[nodiscard]] Parameter& operator[](int index) const noexcept { return *items[size_t(index)]; }
    [[nodiscard]] Parameter* find(std::string_view id) const noexcept;

    [[nodiscard]] auto begin() const noexcept { return items.begin(); }
    [[nodiscard]] auto end() const noexcept { return items.end(); }

private:
    std::vector<std::unique_ptr<Parameter>> items;
};

} // namespace gtr

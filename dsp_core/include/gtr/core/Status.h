#pragma once

#include <string>
#include <utility>

namespace gtr
{

/** Result of an operation that can fail for reasons outside of the program, such as files or presets. */
struct [[nodiscard]] Status
{
    bool ok = true;
    std::string error;

    static Status success() { return {}; }
    static Status failure(std::string message) { return {false, std::move(message)}; }
    explicit operator bool() const noexcept { return ok; }
};

} // namespace gtr

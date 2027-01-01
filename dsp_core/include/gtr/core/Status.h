#pragma once

#include <string>
#include <utility>

namespace gtr
{

/** Result of an operation that can fail for reasons outside of the program, such as files or presets. */
struct [[nodiscard]] Status
{
    bool ok = true;    ///< Whether the operation succeeded.
    std::string error; ///< A sentence for the user. Empty after a success.

    /** The operation did what it should.
        @return A status without an error. */
    static Status success() { return {}; }
    /** The operation failed and changed nothing, unless its description says otherwise.
        @param message A sentence for the user.
        @return A status with this error. */
    static Status failure(std::string message) { return {false, std::move(message)}; }
    /** Lets a status be tested with `if`.
        @return The same as `ok`. */
    explicit operator bool() const noexcept { return ok; }
};

} // namespace gtr

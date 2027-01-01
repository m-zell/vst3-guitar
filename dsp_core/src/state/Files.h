#pragma once

#include "gtr/core/Status.h"

#include <filesystem>
#include <string>

namespace gtr
{

inline std::filesystem::path pathFromUtf8(const std::string& text)
{
    return {std::u8string(text.begin(), text.end())};
}

inline std::string utf8FromPath(const std::filesystem::path& path)
{
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

/** Writes a new file first and then replaces the old one, so that a full disk never leaves half a file. */
Status writeTextFile(const std::string& path, const std::string& text);

} // namespace gtr

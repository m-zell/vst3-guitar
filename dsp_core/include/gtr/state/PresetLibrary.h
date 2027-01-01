#pragma once

#include "gtr/core/Status.h"
#include "gtr/state/Preset.h"

#include <string>
#include <vector>

namespace gtr
{

/** Refers to a sound that the user can choose: a RigTemplate or a preset in the PresetLibrary. */
struct SoundId
{
    enum class Kind
    {
        None,
        BuiltIn,
        User
    };

    Kind kind = Kind::None;
    std::string name; ///< The id of the template, or the name of the preset.

    bool operator==(const SoundId&) const = default;
};

/**
    The presets of the user: one JSON file each in a folder that all projects share. The name of a preset is the name of
    its file, so files can also be added, renamed and removed outside of the plugin. The favorites are in the file
    favorites.json next to the folder.

    Only for the main thread. Another instance of the plugin can change the files at any time, so the library keeps
    nothing but the last list, see refresh().
*/
class PresetLibrary
{
public:
    static constexpr size_t kMaxFavorites = 8;

    /** Nothing is created before the first preset or favorite is saved. */
    explicit PresetLibrary(std::string dataFolder);

    /** The folder with the preset files. */
    [[nodiscard]] std::string folder() const;
    Status createFolder() const;

    /** Reads the names of the presets and the favorites again. */
    void refresh();
    /** In alphabetical order. */
    [[nodiscard]] const std::vector<std::string>& names() const noexcept { return presetNames; }
    [[nodiscard]] bool contains(const std::string& name) const;

    Status load(const std::string& name, Preset& result) const;
    /** Replaces a preset of the same name. */
    Status save(const std::string& name, Preset preset);
    Status rename(const std::string& name, const std::string& newName);
    Status remove(const std::string& name);

    /** Removes what file systems do not allow in a name. The result can be empty. */
    static std::string validName(const std::string& text);
    /** Adds a number if there is already a preset of this name. */
    [[nodiscard]] std::string unusedName(const std::string& name) const;

    /** For quick changes, in the order in which they were added. At first these are the built-in sounds. */
    [[nodiscard]] const std::vector<SoundId>& favorites() const noexcept { return favoriteList; }
    [[nodiscard]] bool isFavorite(const SoundId& sound) const;
    Status setFavorite(const SoundId& sound, bool isOn);

private:
    [[nodiscard]] std::string pathOf(const std::string& name) const;
    void readFavorites();
    Status writeFavorites() const;

    const std::string root;
    std::vector<std::string> presetNames;
    std::vector<SoundId> favoriteList;
};

/** Whether two rigs have the same modules, connections and settings. Ignores differences that come from rounding, because
    hosts store parameters with less precision. */
bool isSameRig(const AudioGraph& first, const AudioGraph& second);

} // namespace gtr

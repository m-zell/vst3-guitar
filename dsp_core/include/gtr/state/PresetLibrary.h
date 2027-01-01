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
    /** Where a sound comes from. */
    enum class Kind
    {
        None,    ///< No sound, for example after loading a file.
        BuiltIn, ///< A RigTemplate.
        User     ///< A file in the PresetLibrary.
    };

    Kind kind = Kind::None; ///< Decides how to read `name`.
    std::string name;       ///< The id of the template, or the name of the preset.

    /** Compares kind and name.
        @return True if both are the same. */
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
    static constexpr size_t kMaxFavorites = 8; ///< As many as fit into the row of the editor.

    /** Reads the folder. Nothing is created before the first preset or favorite is saved.
        @param dataFolder UTF-8 on every system. */
    explicit PresetLibrary(std::string dataFolder);

    /** The folder with the preset files.
        @return UTF-8 on every system. It may not exist yet, see createFolder(). */
    [[nodiscard]] std::string folder() const;
    /** Creates the folder if it does not exist.
        @return A failure if this is not possible. */
    Status createFolder() const;

    /** Reads the names of the presets and the favorites again. */
    void refresh();
    /** The presets that the last refresh() has found.
        @return In alphabetical order. */
    [[nodiscard]] const std::vector<std::string>& names() const noexcept { return presetNames; }
    /** Whether there is a preset of exactly this name.
        @param name One of names().
        @return As of the last refresh(). */
    [[nodiscard]] bool contains(const std::string& name) const;

    /** Reads a preset.
        @param name   One of names().
        @param result Stays as it was after a failure.
        @return As loadPresetFile(). */
    Status load(const std::string& name, Preset& result) const;
    /** Writes a preset. Replaces one of the same name.
        @param name   See validName().
        @param preset Its own name is replaced.
        @return A failure if the file cannot be written. */
    Status save(const std::string& name, Preset preset);
    /** Renames a preset. A favorite stays one.
        @param name    One of names().
        @param newName Must not be taken.
        @return A failure if this is not possible. */
    Status rename(const std::string& name, const std::string& newName);
    /** Deletes the file of a preset, which cannot be undone.
        @param name One of names().
        @return A failure if this is not possible. */
    Status remove(const std::string& name);

    /** Removes what file systems do not allow in a name.
        @param text Any input of the user.
        @return Can be empty. */
    static std::string validName(const std::string& text);
    /** Adds a number if there is already a preset of this name.
        @param name The wanted name.
        @return A name that is free. */
    [[nodiscard]] std::string unusedName(const std::string& name) const;

    /** The sounds for quick changes. At first these are the built-in ones.
        @return In the order in which they were added. */
    [[nodiscard]] const std::vector<SoundId>& favorites() const noexcept { return favoriteList; }
    /** Whether a sound is among the favorites.
        @param sound Any sound.
        @return As of the last refresh(). */
    [[nodiscard]] bool isFavorite(const SoundId& sound) const;
    /** Adds or removes a favorite and saves the list.
        @param sound Any sound.
        @param isOn  Whether it should be a favorite.
        @return A failure if there are already kMaxFavorites or the list cannot be written. */
    Status setFavorite(const SoundId& sound, bool isOn);

private:
    [[nodiscard]] std::string pathOf(const std::string& name) const;
    void readFavorites();
    Status writeFavorites() const;

    const std::string root;
    std::vector<std::string> presetNames;
    std::vector<SoundId> favoriteList;
};

/** Whether two rigs have the same modules, names, connections and settings. Ignores differences that come from rounding, because
    hosts store parameters with less precision.
    @param first  One rig.
    @param second The other rig.
    @return True if there is no other difference. */
bool isSameRig(const AudioGraph& first, const AudioGraph& second);

} // namespace gtr

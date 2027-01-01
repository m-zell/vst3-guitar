#include "gtr/state/PresetLibrary.h"

#include "Files.h"
#include "gtr/state/RigTemplates.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>

namespace gtr
{

namespace
{

namespace fs = std::filesystem;

constexpr const char* kExtension = ".json";
constexpr const char* kBuiltInPrefix = "builtin:";
constexpr const char* kUserPrefix = "user:";

std::string lowerCase(std::string text)
{
    for (auto& letter : text)
        if (letter >= 'A' && letter <= 'Z')
            letter = char(letter - 'A' + 'a');
    return text;
}

std::string keyOf(const SoundId& sound)
{
    return (sound.kind == SoundId::Kind::BuiltIn ? kBuiltInPrefix : kUserPrefix) + sound.name;
}

SoundId soundOfKey(const std::string& key)
{
    for (const auto& [prefix, kind] : {std::pair(std::string(kBuiltInPrefix), SoundId::Kind::BuiltIn),
                                       std::pair(std::string(kUserPrefix), SoundId::Kind::User)})
        if (key.starts_with(prefix))
            return {kind, key.substr(prefix.size())};
    return {};
}

} // namespace

PresetLibrary::PresetLibrary(std::string dataFolder) : root(std::move(dataFolder))
{
    refresh();
}

std::string PresetLibrary::folder() const
{
    return utf8FromPath(pathFromUtf8(root) / "Presets");
}

Status PresetLibrary::createFolder() const
{
    std::error_code error;
    fs::create_directories(pathFromUtf8(folder()), error);
    return error ? Status::failure("Cannot create the folder \"" + folder() + "\"") : Status::success();
}

std::string PresetLibrary::pathOf(const std::string& name) const
{
    return utf8FromPath(pathFromUtf8(folder()) / pathFromUtf8(name + kExtension));
}

void PresetLibrary::refresh()
{
    presetNames.clear();
    std::error_code error;
    for (fs::directory_iterator entry(pathFromUtf8(folder()), error), end; !error && entry != end; entry.increment(error))
    {
        const auto& path = entry->path();
        const auto name = utf8FromPath(path.stem());
        std::error_code ignored;
        if (lowerCase(utf8FromPath(path.extension())) == kExtension && !name.starts_with('.') && entry->is_regular_file(ignored))
            presetNames.push_back(name);
    }
    std::sort(presetNames.begin(), presetNames.end(),
              [](const std::string& a, const std::string& b) { return std::pair(lowerCase(a), a) < std::pair(lowerCase(b), b); });
    readFavorites();
}

bool PresetLibrary::contains(const std::string& name) const
{
    return std::find(presetNames.begin(), presetNames.end(), name) != presetNames.end();
}

Status PresetLibrary::load(const std::string& name, Preset& result) const
{
    return loadPresetFile(pathOf(name), result);
}

Status PresetLibrary::save(const std::string& name, Preset preset)
{
    if (name.empty() || validName(name) != name)
        return Status::failure("\"" + name + "\" cannot be the name of a preset");
    if (auto status = createFolder(); !status)
        return status;
    preset.name = name;
    auto status = savePresetFile(pathOf(name), preset);
    refresh();
    return status;
}

Status PresetLibrary::rename(const std::string& name, const std::string& newName)
{
    if (name == newName)
        return Status::success();
    if (newName.empty() || validName(newName) != newName)
        return Status::failure("\"" + newName + "\" cannot be the name of a preset");
    const auto from = pathFromUtf8(pathOf(name)), to = pathFromUtf8(pathOf(newName));
    std::error_code error;
    // Many file systems ignore upper and lower case, then a change of the case finds the file itself
    if (fs::exists(to, error) && !fs::equivalent(from, to, error))
        return Status::failure("There is already a preset called \"" + newName + "\"");
    fs::rename(from, to, error);
    if (error)
        return Status::failure("Cannot rename \"" + name + "\"");
    refresh();
    auto isChanged = false;
    for (auto& favorite : favoriteList)
        if (favorite == SoundId{SoundId::Kind::User, name})
        {
            favorite.name = newName;
            isChanged = true;
        }
    return isChanged ? writeFavorites() : Status::success();
}

Status PresetLibrary::remove(const std::string& name)
{
    std::error_code error;
    if (!fs::remove(pathFromUtf8(pathOf(name)), error) || error)
        return Status::failure("Cannot delete \"" + name + "\"");
    refresh();
    return setFavorite({SoundId::Kind::User, name}, false);
}

std::string PresetLibrary::validName(const std::string& text)
{
    std::string name;
    for (const auto letter : text)
    {
        const auto isForbidden =
            (letter >= 0 && letter < ' ') || letter == 127 || std::string("/\\:*?\"<>|").find(letter) != std::string::npos;
        name += isForbidden ? '-' : letter;
    }
    // Windows drops spaces and dots at the end, and a dot at the start hides the file on macOS
    const auto start = name.find_first_not_of(" .");
    if (start == std::string::npos)
        return {};
    name = name.substr(start, name.find_last_not_of(" .") - start + 1);

    // Names of devices on Windows, with and without an extension
    const auto device = lowerCase(name.substr(0, name.find('.')));
    const auto isNumbered =
        device.size() == 4 && (device.starts_with("com") || device.starts_with("lpt")) && device[3] >= '0' && device[3] <= '9';
    if (isNumbered || device == "con" || device == "prn" || device == "aux" || device == "nul")
        name = "_" + name;
    return name;
}

std::string PresetLibrary::unusedName(const std::string& name) const
{
    const auto isUsed = [this](const std::string& candidate)
    {
        return std::any_of(presetNames.begin(), presetNames.end(),
                           [&](const std::string& other) { return lowerCase(other) == lowerCase(candidate); });
    };
    auto result = name;
    for (int number = 2; isUsed(result); ++number)
        result = name + " " + std::to_string(number);
    return result;
}

// ================= Favorites =================

void PresetLibrary::readFavorites()
{
    favoriteList.clear();
    std::ifstream file(pathFromUtf8(root) / "favorites.json", std::ios::binary);
    const auto json = file ? nlohmann::json::parse(file, nullptr, false) : nlohmann::json();
    if (!json.is_array()) // none saved yet, or damaged
    {
        for (const auto& entry : rigTemplates())
            if (favoriteList.size() < kMaxFavorites)
                favoriteList.push_back({SoundId::Kind::BuiltIn, entry.id});
        return;
    }
    for (const auto& entry : json)
        if (const auto sound = entry.is_string() ? soundOfKey(entry.get<std::string>()) : SoundId();
            sound.kind != SoundId::Kind::None && !isFavorite(sound) && favoriteList.size() < kMaxFavorites)
            favoriteList.push_back(sound);
}

Status PresetLibrary::writeFavorites() const
{
    std::error_code error;
    fs::create_directories(pathFromUtf8(root), error);
    auto json = nlohmann::json::array();
    for (const auto& favorite : favoriteList)
        json.push_back(keyOf(favorite));
    return writeTextFile(utf8FromPath(pathFromUtf8(root) / "favorites.json"),
                         json.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n");
}

bool PresetLibrary::isFavorite(const SoundId& sound) const
{
    return std::find(favoriteList.begin(), favoriteList.end(), sound) != favoriteList.end();
}

Status PresetLibrary::setFavorite(const SoundId& sound, bool isOn)
{
    readFavorites(); // another instance may have changed them
    if (sound.kind == SoundId::Kind::None || isFavorite(sound) == isOn)
        return Status::success();
    if (!isOn)
        std::erase(favoriteList, sound);
    else
    {
        // Files that were deleted outside of the plugin must not take up a place
        std::erase_if(favoriteList, [this](const SoundId& favorite)
                      { return favorite.kind == SoundId::Kind::User && !contains(favorite.name); });
        if (favoriteList.size() >= kMaxFavorites)
            return Status::failure("There is room for " + std::to_string(kMaxFavorites) + " favorites. Remove a star first.");
        favoriteList.push_back(sound);
    }
    return writeFavorites();
}

// ================= Comparison =================

bool isSameRig(const AudioGraph& first, const AudioGraph& second)
{
    if (first.nodes().size() != second.nodes().size() || first.connections().size() != second.connections().size())
        return false;
    for (const auto& connection : first.connections())
        if (std::find(second.connections().begin(), second.connections().end(), connection) == second.connections().end())
            return false;
    for (const auto& node : first.nodes())
    {
        const auto* other = second.find(node.id);
        if (other == nullptr || other->type != node.type || other->label != node.label || other->bypassed != node.bypassed ||
            other->state.properties != node.state.properties || other->state.parameters.size() != node.state.parameters.size())
            return false;
        for (const auto& [id, value] : node.state.parameters)
        {
            const auto match = other->state.parameters.find(id);
            if (match == other->state.parameters.end() || std::abs(match->second - value) > 1e-4 * std::max(1.0, std::abs(value)))
                return false;
        }
    }
    return true;
}

} // namespace gtr

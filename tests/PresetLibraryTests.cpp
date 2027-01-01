#include "TestHelpers.h"
#include "doctest.h"
#include "gtr/Engine.h"
#include "gtr/state/PresetLibrary.h"
#include "gtr/state/RigTemplates.h"

#include <fstream>

using namespace gtr;
namespace fs = std::filesystem;

TEST_SUITE_BEGIN("library");

namespace
{

struct TemporaryFolder
{
    TemporaryFolder() : path(fs::temp_directory_path() / "guitar_library_test") { fs::remove_all(path); }
    ~TemporaryFolder()
    {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    [[nodiscard]] std::string text() const { return path.string(); }
    fs::path path;
};

SoundId user(const std::string& name)
{
    return {SoundId::Kind::User, name};
}
SoundId builtIn(const std::string& name)
{
    return {SoundId::Kind::BuiltIn, name};
}

} // namespace

TEST_CASE("presets are saved, listed, renamed and deleted")
{
    const TemporaryFolder folder;
    PresetLibrary library(folder.text());
    CHECK(library.names().empty());
    CHECK_FALSE(fs::exists(folder.path)); // opening the plugin leaves no traces

    auto preset = makeDefaultPreset();
    preset.graph.find("preamp_a")->state.parameters["volume"] = 7;
    REQUIRE(library.save("zebra", preset));
    REQUIRE(library.save("Blues", preset));
    REQUIRE(library.save("M\xC3\xBCnchen", preset));
    CHECK(library.names() == std::vector<std::string>{"Blues", "M\xC3\xBCnchen", "zebra"});

    Preset loaded;
    REQUIRE(library.load("M\xC3\xBCnchen", loaded));
    CHECK(loaded.name == "M\xC3\xBCnchen");
    CHECK(isSameRig(loaded.graph, preset.graph));

    CHECK_FALSE(library.rename("zebra", "Blues")); // never replaces another preset
    REQUIRE(library.rename("Blues", "blues"));
    REQUIRE(library.rename("zebra", "Ape"));
    CHECK(library.names() == std::vector<std::string>{"Ape", "blues", "M\xC3\xBCnchen"});
    REQUIRE(library.remove("Ape"));
    CHECK_FALSE(library.remove("Ape"));
    CHECK_FALSE(library.contains("Ape"));
    CHECK_FALSE(library.load("Ape", loaded));

    // Files that the user copied into the folder appear, others do not
    fs::copy_file(fs::path(library.folder()) / "blues.json", fs::path(library.folder()) / "From a friend.json");
    std::ofstream(fs::path(library.folder()) / "notes.txt") << "text";
    library.refresh();
    CHECK(library.names() == std::vector<std::string>{"blues", "From a friend", "M\xC3\xBCnchen"});
}

TEST_CASE("names are possible on every system")
{
    CHECK(PresetLibrary::validName("  AC/DC: live? ") == "AC-DC- live-");
    CHECK(PresetLibrary::validName("../secret") == "-secret");
    CHECK(PresetLibrary::validName(" .. ").empty());
    CHECK(PresetLibrary::validName("Con") == "_Con");
    CHECK(PresetLibrary::validName("lpt1.x") == "_lpt1.x");
    CHECK(PresetLibrary::validName("Concert") == "Concert");

    const TemporaryFolder folder;
    PresetLibrary library(folder.text());
    CHECK_FALSE(library.save("../outside", makeDefaultPreset()));
    CHECK_FALSE(library.save("", makeDefaultPreset()));
    REQUIRE(library.save("Lead", makeDefaultPreset()));
    CHECK(library.unusedName("Rhythm") == "Rhythm");
    CHECK(library.unusedName("lead") == "lead 2");
}

TEST_CASE("favorites start with the built-in sounds and follow their presets")
{
    const TemporaryFolder folder;
    PresetLibrary library(folder.text());
    CHECK(library.favorites().size() == rigTemplates().size());
    CHECK(library.isFavorite(builtIn("black_anvil")));

    REQUIRE(library.save("Solo", makeDefaultPreset()));
    REQUIRE(library.setFavorite(user("Solo"), true));
    REQUIRE(library.setFavorite(builtIn("black_anvil"), false));
    REQUIRE(library.rename("Solo", "Big Solo"));

    PresetLibrary other(folder.text()); // as in the next project
    CHECK(other.isFavorite(user("Big Solo")));
    CHECK_FALSE(other.isFavorite(builtIn("black_anvil")));
    REQUIRE(other.remove("Big Solo"));
    library.refresh();
    CHECK_FALSE(library.isFavorite(user("Big Solo")));

    for (size_t i = library.favorites().size(); i < PresetLibrary::kMaxFavorites; ++i)
    {
        const auto name = "Sound " + std::to_string(i);
        REQUIRE(library.save(name, makeDefaultPreset()));
        REQUIRE(library.setFavorite(user(name), true));
    }
    CHECK_FALSE(library.setFavorite(builtIn("black_anvil"), true));

    // None at all is a choice too
    while (!library.favorites().empty())
        REQUIRE(library.setFavorite(SoundId(library.favorites().front()), false));
    other.refresh();
    CHECK(other.favorites().empty());

    std::ofstream(folder.path / "favorites.json") << "damaged";
    other.refresh();
    CHECK(other.favorites().size() == rigTemplates().size());
}

TEST_CASE("changes to a rig are noticed, rounding is not")
{
    Engine engine(test::builtinRegistry());
    const auto saved = engine.graph();
    CHECK(isSameRig(saved, engine.graph()));

    auto* treble = engine.findParameter("preamp_a/treble");
    const auto before = treble->normalized();
    treble->setNormalized(before + 1e-7);
    CHECK(isSameRig(saved, engine.graph()));
    treble->setNormalized(before + 0.02);
    CHECK_FALSE(isSameRig(saved, engine.graph()));

    auto changed = saved;
    changed.find("chorus")->bypassed = false;
    CHECK_FALSE(isSameRig(saved, changed));
    changed = saved;
    changed.disconnect("path_a", AudioGraph::outputId(1));
    CHECK_FALSE(isSameRig(saved, changed));
}

TEST_CASE("a project remembers that its preset was changed")
{
    auto preset = makeDefaultPreset();
    Preset loaded;
    REQUIRE(presetFromJson(presetToJson(preset), loaded));
    CHECK_FALSE(loaded.modified);
    preset.modified = true;
    REQUIRE(presetFromJson(presetToJson(preset), loaded));
    CHECK(loaded.modified);
}

TEST_SUITE_END();

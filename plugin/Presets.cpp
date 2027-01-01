// Choosing, saving and managing sounds, and what Undo needs to know about them
#include "Plugin.h"

#include "Theme.h"
#include "gtr/graph/GraphEditing.h"
#include "gtr/state/RigTemplates.h"

#include <algorithm>
#include <cctype>

using namespace iplug;
using namespace igraphics;
using gtr::SoundId;
using Kind = gtr::SoundId::Kind;

namespace
{

/** Ignores upper and lower case of the English letters. */
bool containsText(const std::string& text, const std::string& part)
{
    const auto isSame = [](char a, char b) { return std::tolower(uint8_t(a)) == std::tolower(uint8_t(b)); };
    return std::search(text.begin(), text.end(), part.begin(), part.end(), isSame) != text.end();
}

} // namespace

/** The preamp that is heard, because its controls matter most. */
std::string GuitarPlugin::mainNodeOf(const gtr::AudioGraph& graph)
{
    std::vector<std::string> muted;
    for (const auto& node : graph.nodes())
        if (const auto mute = node.state.parameters.find("mute");
            node.type == gtr::editing::kPathType && mute != node.state.parameters.end() && mute->second >= 0.5)
            muted.push_back(node.id);
    const auto layout = RoutingLayout::of(graph, muted);
    for (const auto& node : graph.nodes())
    {
        const auto* type = registry().find(node.type);
        const auto* block = layout.find(node.id);
        if (type != nullptr && type->category == gtr::ModuleCategory::Preamp && block != nullptr && block->audible)
            return node.id;
    }
    return graph.nodes().empty() ? std::string() : graph.nodes().front().id;
}

std::string GuitarPlugin::dataFolder()
{
    WDL_String path;
    AppSupportPath(path);
    return std::string(path.Get()) + "/" + PLUG_MFR + "/" + PLUG_NAME;
}

// ================= The current sound =================

void GuitarPlugin::setCurrentSound(SoundId id, bool isModified)
{
    sound.id = std::move(id);
    sound.saved.reset();
    if (!isModified)
        sound.saved = engine.graph();
}

bool GuitarPlugin::isSoundModified() const
{
    return !sound.saved || !gtr::isSameRig(*sound.saved, engine.graph());
}

std::string GuitarPlugin::nameOf(const SoundId& id)
{
    if (id.kind == Kind::BuiltIn)
        if (const auto* entry = gtr::findRigTemplate(id.name))
            return entry->name;
    return id.kind == Kind::User ? id.name : "Unsaved Rig";
}

void GuitarPlugin::choose(const SoundId& id)
{
    gtr::AudioGraph graph;
    auto mainNode = selectedNode;
    if (id.kind == Kind::BuiltIn)
    {
        const auto* entry = gtr::findRigTemplate(id.name);
        if (entry == nullptr)
            return;
        graph = entry->graph;
        mainNode = entry->mainNode;
    }
    else
    {
        gtr::Preset preset;
        if (const auto status = library.load(id.name, preset); !status)
        {
            message = status.error;
            return;
        }
        graph = std::move(preset.graph);
        mainNode = mainNodeOf(graph);
    }

    const auto wasModified = isSoundModified();
    const auto before = nameOf(sound.id);
    HistoryStep step{engine.graph(), sound, true};
    if (!applyRouting(graph))
        return;
    remember(std::move(step));
    setCurrentSound(id);
    selectedNode = mainNode;
    selectSomethingThatExists();
    if (wasModified && message.empty())
        message = "Undo brings back your changes to \"" + before + "\"";
}

void GuitarPlugin::chooseNeighbour(int step)
{
    library.refresh();
    std::vector<SoundId> all;
    for (const auto& entry : gtr::rigTemplates())
        all.push_back({Kind::BuiltIn, entry.id});
    for (const auto& name : library.names())
        all.push_back({Kind::User, name});
    const auto current = std::find(all.begin(), all.end(), sound.id);
    const auto count = int(all.size());
    const auto index = current != all.end() ? int(current - all.begin()) + step : step > 0 ? 0 : count - 1;
    choose(all[size_t((index + count) % count)]);
}

// ================= Saving =================

void GuitarPlugin::saveSound()
{
    if (sound.id.kind == Kind::User)
        saveSoundAs(sound.id.name);
    else
        askForNameToSave(); // the built-in sounds stay as they are
}

void GuitarPlugin::askForNameToSave()
{
    if (presetDisplay == nullptr)
        return;
    library.refresh();
    const auto suggestion = library.unusedName(sound.id.kind == Kind::None ? "My Rig" : nameOf(sound.id));
    message = "Enter a name for the preset";
    askForText(presetDisplay->nameArea(), suggestion,
               [this](const std::string& text)
               {
                   message.clear();
                   const auto name = gtr::PresetLibrary::validName(text);
                   if (name.empty())
                       return;
                   library.refresh();
                   if (library.unusedName(name) != name)
                       message = "There is already a preset called \"" + name + "\". Choose another name, or select it and save.";
                   else
                       saveSoundAs(name);
               });
}

void GuitarPlugin::saveSoundAs(const std::string& name)
{
    const auto status = library.save(name, engine.savePreset(name));
    message = status ? "Saved \"" + name + "\"" : status.error;
    if (status)
    {
        setCurrentSound({Kind::User, name});
        DirtyParametersFromUI(); // the project stores the name
    }
    layoutOutdated = true;
}

void GuitarPlugin::askForPresetToImport()
{
    WDL_String name, folder;
    GetUI()->PromptForFile(name, folder, EFileAction::Open, "json",
                           [this](const WDL_String& file, const WDL_String&)
                           {
                               if (file.GetLength() == 0)
                                   return;
                               gtr::Preset preset;
                               auto status = gtr::loadPresetFile(file.Get(), preset);
                               if (status) // modules that this version does not know must not get into the list
                                   status = preset.graph.validate(registry());
                               auto title = std::string(file.get_filepart());
                               title = gtr::PresetLibrary::validName(title.substr(0, title.rfind('.')));
                               library.refresh();
                               title = library.unusedName(title.empty() ? "Imported" : title);
                               if (status)
                                   status = library.save(title, preset);
                               layoutOutdated = true;
                               if (status)
                                   choose({Kind::User, title});
                               else
                                   message = status.error;
                           });
}

// ================= The list =================

PresetBrowser::Actions GuitarPlugin::browserActions()
{
    PresetBrowser::Actions actions;
    const auto update = [this] { layoutOutdated = true; };
    actions.choose = [this](const SoundId& id) { choose(id); };
    actions.toggleFavorite = [this, update](const SoundId& id)
    {
        const auto status = library.setFavorite(id, !library.isFavorite(id));
        message = status.error;
        update();
    };
    actions.rename = [this, update](const std::string& name, const IRECT& area)
    {
        askForText(area, name,
                   [this, update, name](const std::string& text)
                   {
                       const auto newName = gtr::PresetLibrary::validName(text);
                       if (newName.empty())
                           return;
                       const auto status = library.rename(name, newName);
                       message = status.error;
                       if (status && sound.id == SoundId{Kind::User, name})
                       {
                           sound.id.name = newName;
                           DirtyParametersFromUI();
                       }
                       update();
                   });
    };
    actions.remove = [this, update](const std::string& name)
    {
        const auto status = library.remove(name);
        message = status ? "Deleted \"" + name + "\"" : status.error;
        if (status && sound.id == SoundId{Kind::User, name}) // it still plays, but now only this project has it
            setCurrentSound({}, true);
        update();
    };
    actions.search = [this, update](const IRECT& area)
    {
        askForText(area, browser.filter,
                   [this, update](const std::string& text)
                   {
                       browser.filter = text;
                       browser.scroll = {};
                       update();
                   });
    };
    actions.clearSearch = [this, update]
    {
        browser.filter.clear();
        update();
    };
    actions.importFile = [this] { askForPresetToImport(); };
    actions.showFolder = [this]
    {
        const auto status = library.createFolder();
        WDL_String path(library.folder().c_str());
        if (!status || !GetUI()->RevealPathInExplorerOrFinder(path, false))
            message = status ? "The presets are in " + library.folder() : status.error;
    };
    actions.close = [this, update]
    {
        browser = {};
        update();
    };
    return actions;
}

void GuitarPlugin::layOutBrowser(IGraphics* graphics, const IRECT& window, const IRECT& panel)
{
    std::vector<PresetBrowser::Item> builtIn, user;
    const auto add = [&](std::vector<PresetBrowser::Item>& list, const SoundId& id, const std::string& caption)
    {
        const auto name = nameOf(id);
        if (containsText(name, browser.filter) || containsText(caption, browser.filter))
            list.push_back({id, name, caption, library.isFavorite(id), id == sound.id});
    };
    for (const auto& entry : gtr::rigTemplates())
        add(builtIn, {Kind::BuiltIn, entry.id}, entry.description);
    for (const auto& name : library.names())
        add(user, {Kind::User, name}, "");
    graphics->AttachControl(new PresetBrowser(window, panel, std::move(builtIn), std::move(user), browser, browserActions()));
}

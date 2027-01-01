// The editor. RoutingView shows the signal flow, below it are the parameters of the selected module. They are built from
// the descriptions of the modules, so a new module appears everywhere without any work here.
#include "Plugin.h"

#include "EditorControls.h"
#include "PresetControls.h"
#include "RoutingView.h"
#include "Theme.h"
#include "gtr/graph/GraphEditing.h"
#include "gtr/graph/PlacementRules.h"
#include "gtr/state/RigTemplates.h"

#include <algorithm>

using namespace iplug;
using namespace igraphics;
using gtr::AudioGraph;
namespace editing = gtr::editing;

namespace
{

constexpr float kHeaderHeight = 62, kFavoritesHeight = 42, kRoutingHeight = 300, kFooterHeight = 28, kMargin = 12;
/** The part of the lower panel with the name of the module and its actions. */
constexpr float kModuleHeader = 46;
constexpr size_t kMaxUndo = 100;

std::string fileName(const std::string& path)
{
    return path.substr(path.find_last_of("/\\") + 1);
}

} // namespace

void GuitarPlugin::layOut(IGraphics* graphics)
{
    graphics->LoadFont("Roboto", ROBOTO_FN);
    graphics->LoadFont("Roboto Medium", ROBOTO_MEDIUM_FN);
    graphics->EnableMouseOver(true);
    const auto bounds = graphics->GetBounds();
    graphics->AttachPanelBackground(IPattern::CreateLinearGradient(bounds.GetFromTop(kHeaderHeight + kFavoritesHeight),
                                                                   EDirection::Vertical,
                                                                   {{theme::windowTop, 0}, {theme::windowBottom, 1}}));
    nextSoundCheck = {};
    textReceiver = new TextReceiver();
    graphics->AttachControl(textReceiver);

    layOutHeader(graphics, bounds.GetFromTop(kHeaderHeight).GetPadded(-kMargin, -11, -kMargin, -11));
    layOutFavorites(graphics,
                    bounds.GetReducedFromTop(kHeaderHeight).GetFromTop(kFavoritesHeight).GetPadded(-kMargin, 0, -kMargin, -10));

    const auto belowFavorites = bounds.GetReducedFromTop(kHeaderHeight + kFavoritesHeight);
    routingView = new RoutingView(belowFavorites.GetFromTop(kRoutingHeight), *this, engine.graph(), routingScroll);
    graphics->AttachControl(routingView);

    const auto module = belowFavorites.GetReducedFromTop(kRoutingHeight)
                            .GetReducedFromBottom(kFooterHeight)
                            .GetPadded(-kMargin, -kMargin, -kMargin, 0);
    graphics->AttachControl(new ModulePanel(module, kModuleHeader, colorOfSelected()));
    layOutModule(graphics, module.GetPadded(-kMargin, -10, -kMargin, -8));

    const auto footer = bounds.GetFromBottom(kFooterHeight).GetHPadded(-kMargin - 4);
    statusText = new ITextControl(footer.GetReducedFromRight(180), "", theme::font(14, theme::dimmed, EAlign::Near));
    latencyText =
        new ITextControl(footer.GetFromRight(170).GetReducedFromRight(14), "", theme::font(14, theme::dimmed, EAlign::Far));
    graphics->AttachControl(statusText);
    graphics->AttachControl(latencyText);

    if (browser.isOpen)
        layOutBrowser(graphics, belowFavorites, IRECT::MakeXYWH(bounds.L + 190, belowFavorites.T + 2, 720, 470));

    graphics->AttachCornerResizer(EUIResizerMode::Scale, false, theme::outline, theme::accent, theme::accent, 14);
    graphics->AttachPopupMenuControl(theme::font(15, theme::text, EAlign::Near));
    auto* popup = graphics->GetPopupMenuControl();
    popup->SetPanelColor(theme::raised);
    popup->SetPanelBorderColor(theme::outline);
    popup->SetCellBackgroundColor(theme::accent);
    popup->SetItemColor(theme::text);
    popup->SetItemMouseoverColor(theme::window);
    popup->SetDisabledItemColor(theme::menuTitle);
    popup->SetSeparatorColor(theme::outline);
    updateTexts();
}

const IColor& GuitarPlugin::colorOfSelected() const
{
    const auto graph = engine.graph();
    const auto* node = graph.find(selectedNode);
    const auto* type = node != nullptr ? registry().find(node->type) : nullptr;
    return theme::categoryColor(type != nullptr ? type->category : gtr::ModuleCategory::Utility);
}

void GuitarPlugin::layOutHeader(IGraphics* graphics, const IRECT& area)
{
    graphics->AttachControl(new Logo(area.GetFromLeft(290)));
    auto rest = area.GetReducedFromLeft(250);
    const auto take = [&rest](float width, float gap)
    {
        const auto taken = rest.GetFromLeft(width);
        rest = rest.GetReducedFromLeft(width + gap);
        return taken.GetMidVPadded(15);
    };
    const auto addButton = [&](float width, float gap, const char* label, std::function<void()> action, bool enabled = true)
    { graphics->AttachControl(new TextButton(take(width, gap), label, std::move(action), false, enabled)); };

    addButton(26, 3, "<", [this] { chooseNeighbour(-1); });
    presetDisplay = new PresetDisplay(take(286, 3),
                                      [this]
                                      {
                                          library.refresh();
                                          browser = {.isOpen = !browser.isOpen};
                                          layoutOutdated = true;
                                      });
    graphics->AttachControl(presetDisplay);
    addButton(26, 8, ">", [this] { chooseNeighbour(1); });
    addButton(50, 5, "Save", [this] { saveSound(); });
    addButton(66, 16, "Save As", [this] { askForNameToSave(); });
    addButton(50, 5, "Undo", [this] { stepThroughHistory(undoSteps, redoSteps); }, !undoSteps.empty());
    addButton(50, 16, "Redo", [this] { stepThroughHistory(redoSteps, undoSteps); }, !redoSteps.empty());
    headerTuner = new TunerDisplay(rest.GetMidVPadded(16));
    graphics->AttachControl(headerTuner);
}

void GuitarPlugin::layOutFavorites(IGraphics* graphics, const IRECT& area)
{
    std::vector<gtr::SoundId> shown;
    for (const auto& favorite : library.favorites())
        if (favorite.kind == gtr::SoundId::Kind::BuiltIn ? gtr::findRigTemplate(favorite.name) != nullptr
                                                         : library.contains(favorite.name))
            shown.push_back(favorite);
    if (shown.empty())
    {
        graphics->AttachControl(new ITextControl(area, "Give sounds a star in the list of presets to switch to them here",
                                                 theme::font(14, theme::dimmed)));
        return;
    }
    // Few favorites have room for a description
    const auto count = int(shown.size());
    for (int i = 0; i < count; ++i)
    {
        const auto& id = shown[size_t(i)];
        const auto* entry = id.kind == gtr::SoundId::Kind::BuiltIn ? gtr::findRigTemplate(id.name) : nullptr;
        const auto caption = count > 4 ? std::string() : entry != nullptr ? entry->description : std::string("my preset");
        const auto gap = count > 4 ? 3.0f : 4.0f;
        graphics->AttachControl(new TextButton(
            area.SubRectHorizontal(std::max(count, 3), i)
                .GetPadded(i == 0 ? 0 : -gap, 0, i + 1 == std::max(count, 3) ? 0 : -gap, 0),
            nameOf(id), [this, id] { choose(id); }, id == sound.id, true, caption, true));
    }
}

void GuitarPlugin::layOutModule(IGraphics* graphics, const IRECT& area)
{
    const auto graph = engine.graph();
    const auto* node = graph.find(selectedNode);
    const auto* type = node != nullptr ? registry().find(node->type) : nullptr;
    const auto isTuner = selectedNode == gtr::Engine::kTunerId, isOutput = selectedNode == gtr::Engine::kOutputId;

    // ---- Name and actions ----
    auto header = area.GetFromTop(26);
    if (node != nullptr)
    {
        const auto addButton = [&](float width, const char* label, std::function<void()> action, bool enabled = true)
        {
            graphics->AttachControl(new TextButton(header.GetFromRight(width), label, std::move(action), false, enabled));
            header = header.GetReducedFromRight(width + 6);
        };
        const auto id = selectedNode;
        auto doubled = graph;
        editing::duplicatePath(doubled, registry(), id);
        const auto canDuplicate = gtr::placement::isAllowed(graph, doubled, registry());
        addButton(
            74, "Remove", [this, id]
            { changeRouting([id](AudioGraph& changed) { return editing::remove(changed, id) ? id : std::string(); }); },
            gtr::placement::canRemove(graph, registry(), id));
        addButton(
            104, editing::isInParallelPath(graph, id) ? "Duplicate Path" : "Duplicate",
            [this, id] { changeRouting([id](AudioGraph& changed) { return editing::duplicatePath(changed, registry(), id); }); },
            canDuplicate);
        const auto splitArea = header.GetFromRight(124);
        addButton(124, "Add Parallel Path", [this, id, splitArea] { routingView->openSplitMenu(id, splitArea); });
        const auto replaceArea = header.GetFromRight(80);
        addButton(
            80, "Replace...", [this, id, replaceArea] { routingView->openReplaceMenu(id, replaceArea); },
            routingView->canReplace(id));
    }
#ifndef AU_API // which has no auxiliary outputs
    if (!isOutput)
    {
        const auto source = isTuner ? std::string(AudioGraph::kInput) : selectedNode;
        header = header.GetReducedFromRight(14);
        for (int bus = gtr::kNumOutputBuses - 1; bus >= 1; --bus)
        {
            const auto isSending = std::any_of(graph.connections().begin(), graph.connections().end(), [&](const auto& c)
                                               { return c.from == source && c.to == AudioGraph::outputId(bus); });
            const auto toggleSend = [this, source, bus]
            {
                changeRouting(
                    [&](AudioGraph& changed)
                    {
                        editing::toggleSend(changed, source, bus);
                        return selectedNode;
                    });
            };
            graphics->AttachControl(new TextButton(header.GetFromRight(46), "Aux " + std::to_string(bus), toggleSend, isSending));
            header = header.GetReducedFromRight(50);
        }
        graphics->AttachControl(
            new ITextControl(header.GetFromRight(60), "Send to", theme::font(14, theme::dimmed, EAlign::Center)));
        header = header.GetReducedFromRight(66);
    }
#endif

    const auto typeName = isTuner           ? std::string("Input & Tuner")
                          : isOutput        ? std::string("Master Output")
                          : type != nullptr ? type->name
                                            : std::string();
    const auto title = node != nullptr && !node->label.empty() ? node->label : typeName;
    const auto titleFont = theme::strongFont(21, theme::text, EAlign::Near);
    IRECT measured;
    const auto titleWidth = std::min(header.W(), graphics->MeasureText(titleFont, title.c_str(), measured) + 6);
    const auto titleArea = header.GetFromLeft(titleWidth);
    graphics->AttachControl(new ITextControl(titleArea, title.c_str(), titleFont));
    header = header.GetReducedFromLeft(titleWidth + 6);
    if (node != nullptr && header.W() > 62)
    {
        graphics->AttachControl(new TextButton(header.GetFromLeft(62).GetVPadded(-2), "Rename",
                                               [this, title, titleArea, id = selectedNode]
                                               { askForLabel(titleArea.GetFromLeft(200), id, title); }));
        header = header.GetReducedFromLeft(72);
    }
    const auto subtitle = isTuner             ? std::string("hard strumming should reach about -6 dB")
                          : isOutput          ? std::string("volume of the whole rig, always last")
                          : title != typeName ? typeName
                                              : std::string();
    const auto subtitleFont = theme::font(14, theme::dimmed, EAlign::Near);
    if (header.W() > 40 && !subtitle.empty())
        graphics->AttachControl(
            new ITextControl(header, fitText(*graphics, subtitleFont, subtitle, header.W()).c_str(), subtitleFont));

    // ---- Settings that are not numbers ----
    auto controls = area.GetReducedFromTop(kModuleHeader);
    if (auto* module = engine.module(selectedNode))
        for (const auto& property : module->properties())
        {
            const auto isFile = property.kind == gtr::PropertyInfo::Kind::File;
            const auto row = controls.GetFromTop(26);
            controls = controls.GetReducedFromTop(38);
            const auto value = module->property(property.id);
            const auto shown = value.empty() ? std::string(isFile ? "No file" : "Empty") : isFile ? fileName(value) : value;
            const auto valueArea = row.GetReducedFromLeft(182);
            const auto valueFont = theme::font(14, value.empty() ? theme::faint : theme::text, EAlign::Near);
            graphics->AttachControl(
                new TextButton(row.GetFromLeft(170), (isFile ? "Load " : "Edit ") + property.name + "...",
                               [this, id = selectedNode, property, value, isFile, textArea = valueArea.GetFromLeft(400)]
                               {
                                   if (isFile)
                                       askForFile(id, property);
                                   else
                                       askForText(textArea, value, [this, id, property](const std::string& text)
                                                  { setProperty(id, property, text); });
                               }));
            graphics->AttachControl(
                new ITextControl(valueArea, fitText(*graphics, valueFont, shown, valueArea.W()).c_str(), valueFont));
        }

    // ---- Parameters ----
    std::vector<const gtr::ParameterEntry*> parameters;
    for (const auto& entry : engine.parameters())
        if (entry.nodeId == selectedNode)
            parameters.push_back(&entry);
    if (isTuner) // both belong to the guitar and share the first block
        for (const auto& entry : engine.parameters())
            if (entry.nodeId == gtr::Engine::kInputId)
                parameters.insert(parameters.begin(), &entry);
    if (parameters.empty())
    {
        graphics->AttachControl(
            new ITextControl(controls, "Click a block to edit it, or a + to add a module", theme::font(15, theme::dimmed)));
        return;
    }

    // One row of large controls or two rows of smaller ones
    const auto count = int(parameters.size());
    constexpr float largeWidth = 112, smallWidth = 98, smallHeight = 118;
    const auto isLarge = float(count) * largeWidth <= controls.W();
    const auto rows = float(count) * smallWidth <= controls.W() ? 1 : 2;
    const auto columns = rows == 1 ? count : (count + 1) / 2;
    const auto width = std::min(isLarge ? largeWidth : smallWidth, controls.W() / float(columns));
    const auto height = std::min(rows == 1 ? width + 46 : smallHeight, controls.H() / float(rows));
    controls = controls.GetReducedFromTop((controls.H() - height * float(rows)) * 0.4f);
    for (size_t i = 0; i < parameters.size(); ++i)
    {
        const auto cell = IRECT::MakeXYWH(controls.L + width * float(int(i) % columns),
                                          controls.T + height * float(int(i) / columns), width, height)
                              .GetPadded(-4);
        layOutParameter(graphics, cell, *parameters[i]);
    }
    if (isTuner)
    {
        const auto place = controls.GetReducedFromLeft(width * float(parameters.size()) + 20);
        inputMeter =
            new LevelMeter(place.GetFromLeft(place.W() * 0.5f - 8).GetFromTop(100), inputLevels, [this] { inputLevels.reset(); });
        largeTuner = new TunerDisplay(place.GetFromRight(place.W() * 0.5f - 8).GetFromTop(100));
        graphics->AttachControl(inputMeter);
        graphics->AttachControl(largeTuner);
    }
    if (isOutput)
    {
        const auto place = controls.GetReducedFromLeft(width * float(parameters.size()) + 30);
        outputMeter = new LevelMeter(place.GetFromLeft(std::min(place.W(), 520.0f)).GetFromTop(100), outputLevels,
                                     [this] { outputLevels.reset(); });
        graphics->AttachControl(outputMeter);
    }
}

void GuitarPlugin::layOutParameter(IGraphics* graphics, const IRECT& area, const gtr::ParameterEntry& entry)
{
    ParameterBinding binding;
    binding.info = entry.parameter->info();
    binding.slot = entry.slot;
    binding.normalized = entry.parameter->normalized();
    binding.defaultNormalized = engine.isPinned(entry.slot) ? GetParam(entry.slot)->GetDefault(true) // as in the default rig
                                                            : binding.info.toNormalized(binding.info.defaultValue);
    binding.set = [this, address = entry.address](double normalized)
    {
        if (auto* parameter = engine.findParameter(address))
            parameter->setNormalized(normalized);
    };

    switch (binding.info.kind)
    {
        case gtr::ParameterKind::Toggle: graphics->AttachControl(new Switch(area, std::move(binding))); break;
        case gtr::ParameterKind::Choice: graphics->AttachControl(new ChoiceList(area, std::move(binding))); break;
        case gtr::ParameterKind::Continuous:
        case gtr::ParameterKind::Integer: graphics->AttachControl(new Knob(area, std::move(binding), *this)); break;
    }
}

void GuitarPlugin::forgetControls()
{
    statusText = latencyText = nullptr;
    headerTuner = largeTuner = nullptr;
    inputMeter = outputMeter = nullptr;
    presetDisplay = nullptr;
    routingView = nullptr;
    textReceiver = nullptr;
}

void GuitarPlugin::OnUIClose()
{
    forgetControls(); // the window has deleted them
    browser = {};
    library.refresh(); // for the next time
}

void GuitarPlugin::updateEditor()
{
    auto* graphics = GetUI();
    if (graphics == nullptr || routingView == nullptr)
        return;
    // Controls must not be deleted while they handle the mouse, a menu or a text field
    const auto isBusy =
        graphics->ControlIsCaptured() || graphics->GetControlInTextEntry() != nullptr || routingView->isMenuOpen();
    if (layoutOutdated && !isBusy)
    {
        layoutOutdated = false;
        forgetControls();
        graphics->RemoveAllControls();
        layOut(graphics);
        SendCurrentParamValuesFromDelegate();
        graphics->SetAllControlsDirty();
    }
    routingView->refresh();
    updateTexts();
}

void GuitarPlugin::updateTexts()
{
    const auto show = [](ITextControl* control, const std::string& text)
    {
        if (control != nullptr && text != control->GetStr())
        {
            control->SetStr(text.c_str());
            control->SetDirty(false);
        }
    };

    const auto tunerIsOn = valueOf("tuner/enabled") >= 0.5;
    const auto reading = engine.tunerReading();
    for (auto* display : {headerTuner, largeTuner})
        if (display != nullptr)
            display->show(tunerIsOn, reading);
    if (inputMeter != nullptr)
        inputMeter->show(inputLevels);
    if (outputMeter != nullptr)
        outputMeter->show(outputLevels);

    // Comparing the whole rig at every redraw would be a waste
    if (const auto now = std::chrono::steady_clock::now(); presetDisplay != nullptr && now >= nextSoundCheck)
    {
        nextSoundCheck = now + std::chrono::milliseconds(150);
        const auto* origin = sound.id.kind == gtr::SoundId::Kind::BuiltIn ? "built-in"
                             : sound.id.kind == gtr::SoundId::Kind::User  ? "my preset"
                                                                          : "";
        presetDisplay->show(nameOf(sound.id), origin, isSoundModified(), browser.isOpen);
    }

    // What the selected module reports is newer than the last message
    const auto* module = engine.module(selectedNode);
    const auto status = module != nullptr ? module->status() : std::string();
    show(statusText, !status.empty()    ? status
                     : !message.empty() ? message
                                        : "Click + to insert a module.  Click the fork below it to split the signal into a "
                                          "parallel path.  Drag a block to move it.  Right-click for more.");
    show(latencyText, "Latency " + std::to_string(engine.latencySamples()) + " samples");
}

void GuitarPlugin::updateLevels()
{
    // Also while the window is closed, so that it shows an overload when it opens
    const auto now = std::chrono::steady_clock::now();
    const auto seconds = std::chrono::duration<double>(now - lastLevelUpdate).count();
    inputLevels.update(engine.takeInputPeaks(), seconds);
    outputLevels.update(engine.takeOutputPeaks(), seconds);
    lastLevelUpdate = now;
}

// ================= EditorHost =================

double GuitarPlugin::valueOf(const std::string& address) const
{
    const auto* parameter = engine.findParameter(address);
    return parameter != nullptr ? double(parameter->value()) : 0.0;
}

void GuitarPlugin::toggle(const std::string& address)
{
    if (const auto* parameter = engine.findParameter(address))
        setParameter(address, parameter->normalized() >= 0.5 ? 0.0 : 1.0);
}

void GuitarPlugin::setParameter(const std::string& address, double normalized)
{
    for (const auto& entry : engine.parameters())
        if (entry.address == address)
        {
            if (entry.slot >= 0)
                setFromEditor(entry.slot, normalized);
            else
            {
                entry.parameter->setNormalized(normalized);
                layoutOutdated = true; // the control below the routing has no other way to find out
            }
            return;
        }
}

void GuitarPlugin::setFromEditor(int slot, double normalized)
{
    BeginInformHostOfParamChangeFromUI(slot);
    SendParameterValueFromUI(slot, normalized);
    EndInformHostOfParamChangeFromUI(slot);
    SendParameterValueFromDelegate(slot, normalized, true);
}

void GuitarPlugin::select(const std::string& nodeId)
{
    if (nodeId == selectedNode)
        return;
    selectedNode = nodeId;
    message.clear();
    layoutOutdated = true;
}

void GuitarPlugin::askForText(const IRECT& area, const std::string& text, std::function<void(const std::string&)> done)
{
    if (textReceiver != nullptr)
        textReceiver->ask(area, text, std::move(done));
}

void GuitarPlugin::askForLabel(const IRECT& area, const std::string& nodeId, const std::string& current)
{
    askForText(area, current,
               [this, nodeId, current](const std::string& label)
               {
                   if (label != current) // an empty one brings back the name of the module
                       changeRouting(
                           [&](AudioGraph& changed)
                           {
                               changed.find(nodeId)->label = label;
                               return nodeId;
                           });
               });
}

// ================= Routing =================

void GuitarPlugin::changeRouting(const std::function<std::string(AudioGraph&)>& change)
{
    const HistoryStep step{engine.graph(), sound};
    const auto& before = step.graph;
    auto after = before;
    const auto toSelect = change(after);
    if (toSelect.empty() || !gtr::placement::isAllowed(before, after, registry()) || !applyRouting(after))
        return;
    remember(step);

    if (after.find(toSelect) != nullptr || toSelect == gtr::Engine::kTunerId || toSelect == gtr::Engine::kOutputId)
        selectedNode = toSelect;
    else
        for (const auto& connection : before.connections()) // it was removed, so go to what was in front of it
            if (connection.to == toSelect)
                selectedNode = connection.from;
    selectSomethingThatExists();
}

void GuitarPlugin::remember(HistoryStep step)
{
    undoSteps.push_back(std::move(step));
    if (undoSteps.size() > kMaxUndo)
        undoSteps.erase(undoSteps.begin());
    redoSteps.clear();
}

void GuitarPlugin::stepThroughHistory(std::vector<HistoryStep>& from, std::vector<HistoryStep>& to)
{
    if (from.empty())
        return;
    const HistoryStep now{engine.graph(), sound, from.back().withSettings};
    auto target = from.back();
    // Settings that were changed since a change of the routing stay
    if (!target.withSettings)
        for (auto& node : target.graph.nodes())
            if (const auto* current = now.graph.find(node.id); current != nullptr && current->type == node.type)
            {
                node.state = current->state;
                node.bypassed = current->bypassed;
            }
    if (!applyRouting(target.graph))
        return;
    from.pop_back();
    to.push_back(now);
    if (target.withSettings)
    {
        sound = target.sound;
        if (const auto* restored = gtr::findRigTemplate(sound.id.name); sound.id.kind == gtr::SoundId::Kind::BuiltIn && restored)
            selectedNode = restored->mainNode;
    }
    selectSomethingThatExists();
}

bool GuitarPlugin::applyRouting(const AudioGraph& graph)
{
    const auto status = engine.setGraph(graph);
    message = status.error;
    layoutOutdated = true;
    if (!status)
        return false;
    synchronizeHost();
    DirtyParametersFromUI(); // the project has changed
    const auto& entries = engine.parameters();
    if (std::any_of(entries.begin(), entries.end(), [](const auto& entry) { return entry.slot < 0; }))
        message = "All " + std::to_string(NParams()) + " host parameters are in use. Some controls cannot be automated.";
    return true;
}

void GuitarPlugin::selectSomethingThatExists()
{
    if (engine.module(selectedNode) == nullptr && selectedNode != gtr::Engine::kOutputId)
        selectedNode = gtr::Engine::kTunerId;
}

// ================= Files =================

void GuitarPlugin::askForFile(const std::string& nodeId, const gtr::PropertyInfo& property)
{
    WDL_String name, folder;
    GetUI()->PromptForFile(name, folder, EFileAction::Open, property.fileExtensions.c_str(),
                           [this, nodeId, property](const WDL_String& file, const WDL_String&)
                           {
                               if (file.GetLength() > 0)
                                   setProperty(nodeId, property, file.Get());
                           });
}

void GuitarPlugin::setProperty(const std::string& nodeId, const gtr::PropertyInfo& property, const std::string& value)
{
    auto* module = engine.module(nodeId);
    if (module == nullptr)
        return;
    const auto status = module->setProperty(property.id, value);
    message = status.error;
    layoutOutdated = true;
    if (!status || value.empty() || property.activatedBy.empty())
        return;
    // Play what was just entered
    const auto address = nodeId + "/" + property.activatedBy;
    if (const auto* parameter = engine.findParameter(address))
        setParameter(address, parameter->info().toNormalized(property.activationValue));
}

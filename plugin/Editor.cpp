// A generic editor: it builds itself from the descriptions of the modules, so new modules appear without any work here.
// A designed interface can replace this file without touching the rest of the plugin.
#include "Plugin.h"

#include <cmath>

using namespace iplug;
using namespace igraphics;

namespace
{

const IColor background(255, 28, 29, 33), panel(255, 40, 42, 48), highlight(255, 226, 142, 60), textColor(255, 225, 225, 220),
    dimmed(255, 150, 150, 148);

const IText titleText(22, textColor, "Roboto", EAlign::Near), normalText(14, textColor, "Roboto", EAlign::Near),
    dimmedText(13, dimmed, "Roboto", EAlign::Near);

IVStyle style()
{
    return DEFAULT_STYLE.WithColor(kBG, COLOR_TRANSPARENT)
        .WithColor(kFG, IColor(255, 72, 75, 84))
        .WithColor(kPR, highlight)
        .WithColor(kFR, IColor(255, 95, 98, 108))
        .WithColor(kHL, IColor(60, 255, 255, 255))
        .WithColor(kX1, highlight)
        .WithDrawShadows(false)
        .WithEmboss(false)
        .WithRoundness(0.15f)
        .WithLabelText(IText(13, textColor, "Roboto", EAlign::Center))
        .WithValueText(IText(13, dimmed, "Roboto", EAlign::Center));
}

IVStyle buttonStyle(bool selected)
{
    return style()
        .WithColor(kFG, selected ? IColor(255, 120, 82, 44) : IColor(255, 52, 54, 61))
        .WithLabelText(IText(14, textColor, "Roboto", EAlign::Center));
}

} // namespace

void GuitarPlugin::layOut(IGraphics* graphics)
{
    graphics->LoadFont("Roboto", ROBOTO_FN);
    graphics->EnableMouseOver(true);
    graphics->AttachPanelBackground(background);

    const auto bounds = graphics->GetBounds();
    const auto top = bounds.GetFromTop(48).GetPadded(-10);
    graphics->AttachControl(new ITextControl(top.GetFromLeft(120), PLUG_NAME, titleText));
    tunerText = new ITextControl(top.GetFromLeft(560).GetReducedFromLeft(130), "", normalText);
    graphics->AttachControl(tunerText);
    graphics->AttachControl(new IVButtonControl(
        top.GetFromRight(240).GetFromLeft(115),
        [this](IControl* caller)
        {
            SplashClickActionFunc(caller);
            askForPresetToLoad();
        },
        "Load Preset", buttonStyle(false)));
    graphics->AttachControl(new IVButtonControl(
        top.GetFromRight(115),
        [this](IControl* caller)
        {
            SplashClickActionFunc(caller);
            askForPresetToSave();
        },
        "Save Preset", buttonStyle(false)));

    // One button per module, the tuner first because it always comes first
    std::vector<std::pair<std::string, std::string>> modules{{gtr::Engine::kTunerId, "Tuner"}};
    const auto graph = engine.graph();
    for (const auto& node : graph.nodes())
    {
        const auto* info = engine.moduleRegistry().find(node.type);
        modules.emplace_back(node.id, node.label.empty() && info != nullptr ? info->name : node.label);
    }
    const auto list = bounds.GetReducedFromTop(48).GetReducedFromBottom(30).GetFromLeft(200).GetPadded(-10);
    const auto height = std::min(38.0f, list.H() / float(modules.size()));
    for (size_t i = 0; i < modules.size(); ++i)
    {
        const auto& [id, name] = modules[i];
        const auto select = [this, nodeId = id](IControl*)
        {
            selectedNode = nodeId;
            layoutOutdated = true;
        };
        const auto area = list.GetFromTop(height).GetVShifted(height * float(i)).GetVPadded(-2);
        graphics->AttachControl(new IVButtonControl(area, select, name.c_str(), buttonStyle(id == selectedNode)));
    }

    const auto main = bounds.GetReducedFromTop(48).GetReducedFromBottom(30).GetReducedFromLeft(200).GetPadded(-10);
    graphics->AttachControl(new IPanelControl(main, panel));
    layOutNode(graphics, main.GetPadded(-16));

    statusText = new ITextControl(bounds.GetFromBottom(30).GetHPadded(-12), "", dimmedText);
    graphics->AttachControl(statusText);
    updateTexts();
}

void GuitarPlugin::layOutNode(IGraphics* graphics, const IRECT& area)
{
    std::vector<const gtr::ParameterEntry*> parameters;
    for (const auto& entry : engine.parameters())
        if (entry.nodeId == selectedNode && entry.slot >= 0)
            parameters.push_back(&entry);

    // Where the signal comes from and where it goes
    const auto graph = engine.graph();
    std::string route = "Always first, in front of all paths";
    if (selectedNode != gtr::Engine::kTunerId)
    {
        std::string from, to;
        for (const auto& connection : graph.connections())
        {
            if (connection.to == selectedNode)
                from += (from.empty() ? "" : ", ") + connection.from;
            if (connection.from == selectedNode)
                to += (to.empty() ? "" : ", ") + connection.to;
        }
        route = "From " + (from.empty() ? "nowhere" : from) + "  |  to " + (to.empty() ? "nowhere" : to);
    }
    graphics->AttachControl(new ITextControl(area.GetFromTop(20), route.c_str(), dimmedText));

    auto controls = area.GetReducedFromTop(28);
    if (auto* module = engine.module(selectedNode))
        for (const auto& property : module->properties())
        {
            const auto row = controls.GetFromTop(34);
            controls = controls.GetReducedFromTop(42);
            const auto value = module->property(property.id);
            if (property.kind == gtr::PropertyInfo::Kind::File)
                graphics->AttachControl(new IVButtonControl(
                    row.GetFromLeft(190),
                    [this, id = selectedNode, property](IControl* caller)
                    {
                        SplashClickActionFunc(caller);
                        askForImpulseResponse(id, property);
                    },
                    ("Load " + property.name).c_str(), buttonStyle(false)));
            graphics->AttachControl(
                new ITextControl(row.GetReducedFromLeft(205), value.empty() ? "No file" : value.c_str(), dimmedText));
        }

    constexpr int columns = 6;
    const auto rows = std::max(1, int(parameters.size() + columns - 1) / columns);
    for (size_t i = 0; i < parameters.size(); ++i)
    {
        const auto& info = parameters[i]->parameter->info();
        const auto cell = controls.GetGridCell(int(i), std::max(rows, 3), columns).GetPadded(-6);
        if (info.kind == gtr::ParameterKind::Continuous || info.kind == gtr::ParameterKind::Integer)
            graphics->AttachControl(new IVKnobControl(cell, parameters[i]->slot, info.name.c_str(), style(), true));
        else
            graphics->AttachControl(
                new IVSlideSwitchControl(cell.GetMidVPadded(32), parameters[i]->slot, info.name.c_str(), style(), true));
    }
}

void GuitarPlugin::OnUIClose()
{
    tunerText = statusText = nullptr; // the window has deleted them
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

    const auto* tunerOn = engine.findParameter("tuner/enabled");
    const auto reading = engine.tunerReading();
    char text[64] = "Tuner off";
    if (tunerOn != nullptr && tunerOn->value() > 0.5f)
    {
        if (reading.valid())
            std::snprintf(text, sizeof text, "Tuner  %s  %+.0f cents  (%.1f Hz)", reading.noteName().c_str(),
                          double(reading.cents), double(reading.frequency));
        else
            std::snprintf(text, sizeof text, "Tuner  -");
    }
    show(tunerText, text);

    // What the selected module reports is newer than the last message
    const auto* module = engine.module(selectedNode);
    const auto status = module != nullptr ? module->status() : std::string();
    show(statusText, !status.empty()    ? status
                     : !message.empty() ? message
                                        : "Latency: " + std::to_string(engine.latencySamples()) + " samples");
}

// ================= Files =================

void GuitarPlugin::askForPresetToLoad()
{
    WDL_String name, folder;
    GetUI()->PromptForFile(name, folder, EFileAction::Open, "json",
                           [this](const WDL_String& file, const WDL_String&)
                           {
                               if (file.GetLength() == 0)
                                   return;
                               gtr::Preset preset;
                               auto status = gtr::loadPresetFile(file.Get(), preset);
                               if (status)
                                   status = load(preset);
                               message = status ? "Loaded " + std::string(file.Get()) : status.error;
                               if (status)
                                   DirtyParametersFromUI();
                           });
}

void GuitarPlugin::askForPresetToSave()
{
    WDL_String name("My Rig.json"), folder;
    GetUI()->PromptForFile(name, folder, EFileAction::Save, "json",
                           [this](const WDL_String& file, const WDL_String&)
                           {
                               if (file.GetLength() == 0)
                                   return;
                               const auto status = gtr::savePresetFile(file.Get(), engine.savePreset(file.get_filepart()));
                               message = status ? "Saved " + std::string(file.Get()) : status.error;
                           });
}

void GuitarPlugin::askForImpulseResponse(const std::string& nodeId, const gtr::PropertyInfo& property)
{
    WDL_String name, folder;
    GetUI()->PromptForFile(name, folder, EFileAction::Open, property.fileExtensions.c_str(),
                           [this, nodeId, property](const WDL_String& file, const WDL_String&)
                           {
                               auto* module = engine.module(nodeId);
                               if (file.GetLength() == 0 || module == nullptr)
                                   return;
                               const auto status = module->setProperty(property.id, file.Get());
                               message = status ? "" : status.error;
                               layoutOutdated = true;

                               // Play what was just loaded
                               for (const auto& entry : engine.parameters())
                                   if (entry.address == nodeId + "/source" && entry.slot >= 0)
                                   {
                                       BeginInformHostOfParamChangeFromUI(entry.slot);
                                       SendParameterValueFromUI(entry.slot, 1.0);
                                       EndInformHostOfParamChangeFromUI(entry.slot);
                                   }
                           });
}

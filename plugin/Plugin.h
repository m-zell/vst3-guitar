#pragma once

#include "IPlug_include_in_plug_hdr.h"
#include "IControls.h"
#include "EditorControls.h"
#include "EditorHost.h"
#include "RoutingView.h"
#include "gtr/Engine.h"
#include "gtr/state/RigTemplates.h"

#include <chrono>
#include <string>
#include <vector>

/**
    The iPlug2 plugin around gtr::Engine. It only translates: audio buffers, parameters and saved states on one side,
    the engine on the other. There is no signal processing here.

    The parameter with the index i is the host slot i of the engine. The pinned slots belong to the default rig and
    have real names and ranges. The rest is called "Slot n" and serves modules that a preset adds, because hosts do not
    expect the list to change.
*/
class GuitarPlugin final : public iplug::Plugin, private EditorHost
{
public:
    explicit GuitarPlugin(const iplug::InstanceInfo& info);

    void ProcessBlock(iplug::sample** inputs, iplug::sample** outputs, int numFrames) override;
    void OnReset() override;
    void OnParamChange(int index, iplug::EParamSource source, int sampleOffset) override;
    void OnIdle() override;
    void OnUIClose() override;
    bool SerializeState(iplug::IByteChunk& chunk) const override;
    int UnserializeState(const iplug::IByteChunk& chunk, int start) override;

private:
    // ---- Plugin.cpp ----
    static const gtr::ModuleRegistry& registry();
    void defineParameters();
    void copyEngineValuesToParameters();
    [[nodiscard]] const gtr::ParameterEntry* entryOfSlot(int slot) const;
    gtr::Status load(const gtr::Preset& preset);
    /** After every change of the graph. */
    void synchronizeHost();

    // ---- Editor.cpp ----
    void layOut(iplug::igraphics::IGraphics* graphics);
    [[nodiscard]] const iplug::igraphics::IColor& colorOfSelected() const;
    void layOutHeader(iplug::igraphics::IGraphics* graphics, const iplug::igraphics::IRECT& area);
    void layOutTemplates(iplug::igraphics::IGraphics* graphics, const iplug::igraphics::IRECT& area);
    void layOutModule(iplug::igraphics::IGraphics* graphics, const iplug::igraphics::IRECT& area);
    void layOutParameter(iplug::igraphics::IGraphics* graphics, const iplug::igraphics::IRECT& area,
                         const gtr::ParameterEntry& entry);
    void forgetControls();
    void updateEditor();
    void updateTexts();
    void setFromEditor(int slot, double normalized);

    void askForPresetToLoad();
    void askForPresetToSave();
    void askForFile(const std::string& nodeId, const gtr::PropertyInfo& property);
    void askForLabel(const iplug::igraphics::IRECT& area, const std::string& nodeId, const std::string& current);

    /** What Undo and Redo return to. */
    struct HistoryStep
    {
        gtr::AudioGraph graph;
        std::string rigTemplate;
        bool withSettings = false; ///< After a template, which changes all settings. Otherwise only the routing returns.
    };
    bool applyRouting(const gtr::AudioGraph& graph);
    void applyTemplate(const gtr::RigTemplate& chosen);
    void remember(HistoryStep step);
    void stepThroughHistory(std::vector<HistoryStep>& from, std::vector<HistoryStep>& to);
    void selectSomethingThatExists();
    void updateOutputLevels();

    // EditorHost
    [[nodiscard]] const gtr::ModuleRegistry& modules() const override { return registry(); }
    [[nodiscard]] double valueOf(const std::string& address) const override;
    void toggle(const std::string& address) override;
    [[nodiscard]] bool outputHasClipped() const override { return outputLevels.clipped; }
    [[nodiscard]] const std::string& selected() const override { return selectedNode; }
    void select(const std::string& nodeId) override;
    void changeRouting(const std::function<std::string(gtr::AudioGraph&)>& change) override;
    void askForText(const iplug::igraphics::IRECT& area, const std::string& text,
                    std::function<void(const std::string&)> done) override;

    gtr::Engine engine{registry()};

    std::string selectedNode = "preamp_a", message;
    std::string currentTemplate; ///< Id of the template that was chosen last, also after changes to it.
    std::vector<HistoryStep> undoSteps, redoSteps;
    RoutingView::Scroll routingScroll;
    OutputLevels outputLevels;
    std::chrono::steady_clock::time_point lastLevelUpdate = std::chrono::steady_clock::now();
    bool layoutOutdated = false; ///< The controls are rebuilt when none of them is in use, see updateEditor().

    // Belong to the window, nullptr while it is closed
    iplug::igraphics::ITextControl *statusText = nullptr, *latencyText = nullptr;
    TunerDisplay *headerTuner = nullptr, *largeTuner = nullptr;
    LevelMeter* levelMeter = nullptr;
    RoutingView* routingView = nullptr;
    TextReceiver* textReceiver = nullptr;
};

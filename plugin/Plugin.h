#pragma once

#include "IPlug_include_in_plug_hdr.h"
#include "IControls.h"
#include "gtr/Engine.h"

#include <string>

/**
    The iPlug2 plugin around gtr::Engine. It only translates: audio buffers, parameters and saved states on one side,
    the engine on the other. There is no signal processing here.

    The parameter with the index i is the host slot i of the engine. The pinned slots belong to the default rig and
    have real names and ranges. The rest is called "Slot n" and serves modules that a preset adds, because hosts do not
    expect the list to change.
*/
class GuitarPlugin final : public iplug::Plugin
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

    // ---- Editor.cpp ----
    void layOut(iplug::igraphics::IGraphics* graphics);
    void layOutNode(iplug::igraphics::IGraphics* graphics, const iplug::igraphics::IRECT& area);
    void updateTexts();
    void askForPresetToLoad();
    void askForPresetToSave();
    void askForImpulseResponse(const std::string& nodeId, const gtr::PropertyInfo& property);

    gtr::Engine engine{registry()};

    std::string selectedNode = "amp_a", message;
    bool layoutOutdated = false; ///< Set by controls, which must not be deleted while they handle a click.
    iplug::igraphics::ITextControl* tunerText = nullptr;
    iplug::igraphics::ITextControl* statusText = nullptr;
};

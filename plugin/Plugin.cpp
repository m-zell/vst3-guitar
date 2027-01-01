#include "Plugin.h"

#include "IPlug_include_in_plug_src.h"
#include "gtr/state/RigTemplates.h"

using namespace iplug;

static_assert(gtr::Engine::kNumHostSlots == 160, "Hosts identify the plugin by its number of parameters");

GuitarPlugin::GuitarPlugin(const InstanceInfo& info) : Plugin(info, MakeConfig(gtr::Engine::kNumHostSlots, 1))
{
    defineParameters();
    setCurrentSound({gtr::SoundId::Kind::BuiltIn, gtr::rigTemplates().front().id}); // which is the default rig
    SetTailSize(48000 / 2);
    SetLatency(engine.latencySamples());

    mMakeGraphicsFunc = [this] { return igraphics::MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS); };
    mLayoutFunc = [this](igraphics::IGraphics* graphics) { layOut(graphics); };
}

const gtr::ModuleRegistry& GuitarPlugin::registry()
{
    static const auto shared = []
    {
        gtr::ModuleRegistry result;
        gtr::registerBuiltinModules(result);
        return result;
    }();
    return shared;
}

// ================= Parameters =================

namespace
{
/** Hosts show the unit themselves. */
gtr::ParameterInfo withoutUnit(gtr::ParameterInfo info)
{
    info.unit.clear();
    return info;
}
} // namespace

const gtr::ParameterEntry* GuitarPlugin::entryOfSlot(int slot) const
{
    for (const auto& entry : engine.parameters())
        if (entry.slot == slot)
            return &entry;
    return nullptr;
}

void GuitarPlugin::defineParameters()
{
    for (int slot = 0; slot < NParams(); ++slot)
    {
        auto* target = GetParam(slot);
        const auto* entry = engine.isPinned(slot) ? entryOfSlot(slot) : nullptr;
        if (entry == nullptr)
        {
            const auto display = [this, slot](double value, WDL_String& text)
            {
                const auto* current = entryOfSlot(slot);
                text.Set(current == nullptr
                             ? "-"
                             : (current->parameter->info().name + ": " +
                                current->parameter->info().format(current->parameter->info().fromNormalized(value)))
                                   .c_str());
            };
            target->InitDouble(("Slot " + std::to_string(slot + 1)).c_str(), 0, 0, 1, 0.001, "", 0, "", IParam::ShapeLinear(),
                               IParam::kUnitCustom, display);
            continue;
        }

        const auto& info = entry->parameter->info();
        // Hosts start from the default value, so it has to be the value in the default rig and not that of the module
        const double start = entry->parameter->value();
        const auto flags = info.automatable ? 0 : int(IParam::kFlagCannotAutomate);
        switch (info.kind)
        {
            case gtr::ParameterKind::Toggle:
                target->InitBool(entry->label.c_str(), start > 0.5, "", flags, "", "Off", "On");
                break;
            case gtr::ParameterKind::Choice:
                target->InitEnum(entry->label.c_str(), int(start), int(info.choices.size()), "", flags);
                for (size_t i = 0; i < info.choices.size(); ++i)
                    target->SetDisplayText(double(i), info.choices[i].c_str());
                break;
            case gtr::ParameterKind::Integer:
                target->InitInt(entry->label.c_str(), int(start), int(info.minimum), int(info.maximum), info.unit.c_str(), flags);
                break;
            case gtr::ParameterKind::Continuous:
            {
                const auto step = info.maximum - info.minimum > 2 ? 0.1 : 0.01;
                const auto logarithmic = info.scale == gtr::ParameterScale::Logarithmic;
                const auto display = [plain = withoutUnit(info)](double value, WDL_String& text)
                { text.Set(plain.format(value).c_str()); };
                target->InitDouble(entry->label.c_str(), start, info.minimum, info.maximum, logarithmic ? 0.01 : step,
                                   info.unit.c_str(), flags, "",
                                   logarithmic ? static_cast<const IParam::Shape&>(IParam::ShapeExp())
                                               : static_cast<const IParam::Shape&>(IParam::ShapeLinear()),
                                   IParam::kUnitCustom, display);
                break;
            }
        }
    }
    copyEngineValuesToParameters();
}

void GuitarPlugin::copyEngineValuesToParameters()
{
    for (const auto& entry : engine.parameters())
        if (entry.slot >= 0)
            GetParam(entry.slot)->SetNormalized(entry.parameter->normalized());
}

void GuitarPlugin::OnParamChange(int index, EParamSource, int)
{
    engine.setHostValue(index, GetParam(index)->GetNormalized());
}

// ================= Saved state =================

bool GuitarPlugin::SerializeState(IByteChunk& chunk) const
{
    auto preset = engine.savePreset();
    if (sound.id.kind == gtr::SoundId::Kind::BuiltIn)
        preset.rigTemplate = sound.id.name;
    else if (sound.id.kind == gtr::SoundId::Kind::User)
        preset.name = sound.id.name;
    preset.modified = isSoundModified();
    return chunk.PutStr(gtr::presetToJson(preset).c_str()) > 0;
}

int GuitarPlugin::UnserializeState(const IByteChunk& chunk, int start)
{
    WDL_String text;
    const auto end = chunk.GetStr(text, start);
    if (end <= start)
        return -1;
    gtr::Preset preset;
    auto status = gtr::presetFromJson(text.Get(), preset);
    if (status)
        status = load(preset);
    if (!status)
        message = status.error;
    return status ? end : -1;
}

gtr::Status GuitarPlugin::load(const gtr::Preset& preset)
{
    auto status = engine.loadPreset(preset);
    if (!status)
        return status;
    synchronizeHost();
    using Kind = gtr::SoundId::Kind;
    if (!preset.rigTemplate.empty())
        setCurrentSound({Kind::BuiltIn, preset.rigTemplate}, preset.modified);
    else if (!preset.name.empty())
        setCurrentSound({Kind::User, preset.name}, preset.modified);
    else
        setCurrentSound({}, true);
    undoSteps.clear();
    redoSteps.clear();
    selectSomethingThatExists();
    layoutOutdated = true;
    return status;
}

void GuitarPlugin::synchronizeHost()
{
    copyEngineValuesToParameters();
    OnParamReset(kPresetRecall); // replaces host values that were still waiting for the engine
    SetLatency(engine.latencySamples());
}

// ================= Sound =================

void GuitarPlugin::OnReset()
{
    engine.prepare(GetSampleRate());
    SetLatency(engine.latencySamples());
}

void GuitarPlugin::ProcessBlock(sample** inputs, sample** outputs, int numFrames)
{
    engine.process(inputs, NInChansConnected(), outputs, MaxNChannels(ERoute::kOutput), numFrames);
}

void GuitarPlugin::OnIdle()
{
    engine.housekeeping();
    updateOutputLevels();
    updateEditor();
}

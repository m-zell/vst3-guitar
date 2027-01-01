#include "Cabinet.h"

#include "gtr/core/ModuleRegistry.h"
#include "gtr/dsp/Math.h"

#include <utility>

namespace gtr
{

const ModuleInfo& Cabinet::moduleInfo()
{
    static const ModuleInfo info{"cab.speaker", "Cabinet & Microphone", ModuleCategory::Cabinet};
    return info;
}

Cabinet::Cabinet(const ModuleContext& context)
    : ModuleBase(moduleInfo()),
      enclosure(add(ParameterInfo::choice("enclosure", "Enclosure", {"1x10", "1x12", "2x12", "4x12"}, 1))),
      source(add(ParameterInfo::choice("source", "IR Source", {"Stock", "File"}, 0))),
      microphoneOn(add(ParameterInfo::toggle("mic_on", "Microphone Model", true))),
      microphoneType(add(ParameterInfo::choice("mic", "Microphone", {"Dynamic", "Ribbon", "Condenser"}, 0))),
      position(add(ParameterInfo::continuous("position", "Center to Edge", 0, 100, 35, "%"))),
      distance(add(ParameterInfo::continuous("distance", "Distance", 0, 60, 4, "cm"))),
      level(add(ParameterInfo::continuous("level", "Level", -30, 12, 0, "dB"))), loader(context.irLoader)
{
}

Cabinet::~Cabinet()
{
    delete loaded;
    delete retiring;
}

void Cabinet::prepare(double newSampleRate, int maxBlockSize)
{
    const auto rateChanged = newSampleRate != sampleRate;
    sampleRate = newSampleRate;

    if (rateChanged)
    {
        for (int i = 0; i < kNumEnclosures; ++i)
            stock[size_t(i)] = std::make_unique<PreparedIr>(synthesizeCabinet(Enclosure(i), sampleRate));

        // The loaded impulse response belongs to the old rate. No audio runs now, so it can go directly
        delete std::exchange(loaded, nullptr);
        delete std::exchange(retiring, nullptr);
        delete mailbox->slot.acquire();
        if (!irFile.empty())
            (void)IRLoader::loadNow(*mailbox, irFile, sampleRate); // status() keeps the error
    }

    convolver.setTarget(nullptr);
    convolver.prepare(sampleRate, int(IRLoader::kMaxSeconds * sampleRate) + 1);
    microphone.prepare(sampleRate);
    microphoneMix.prepare(sampleRate, 0.02);
    output.prepare(sampleRate, 0.02);
    withoutMicrophone.resize(maxBlockSize);
    reset();
}

void Cabinet::reset() noexcept
{
    collectNewIr();
    convolver.reset();
    microphone.reset();
    microphoneMix.restart();
    output.restart();
}

void Cabinet::collectNewIr() noexcept
{
    if (retiring != nullptr && !convolver.isUsing(retiring))
        mailbox->slot.retire(std::exchange(retiring, nullptr));

    if (retiring == nullptr)
        if (auto* fresh = mailbox->slot.acquire())
            retiring = std::exchange(loaded, fresh);

    const auto useFile = source.get() == Source::File && loaded != nullptr;
    convolver.setTarget(useFile ? loaded : stock[size_t(enclosure.get())].get());
}

void Cabinet::process(AudioBuffer& buffer) noexcept
{
    collectNewIr();
    convolver.process(buffer);

    microphoneMix.setTarget(microphoneOn.get() ? 1.0f : 0.0f);
    if (microphoneMix.isMoving() || microphoneMix.value() > 0)
    {
        const auto direct = withoutMicrophone.view(buffer.numFrames());
        direct.copyFrom(buffer);
        microphone.process(buffer, microphoneType.get(), position.get() * 0.01f, distance.get());
        for (int i = 0; i < buffer.numFrames(); ++i)
        {
            const auto mix = microphoneMix.next();
            for (int channel = 0; channel < kNumChannels; ++channel)
            {
                const auto dry = direct.channel(channel)[i];
                buffer.channel(channel)[i] = dry + mix * (buffer.channel(channel)[i] - dry);
            }
        }
    }

    output.setTarget(decibelsToGain(level.get()));
    for (int i = 0; i < buffer.numFrames(); ++i)
    {
        const auto gain = output.next();
        buffer.channel(0)[i] *= gain;
        buffer.channel(1)[i] *= gain;
    }
}

std::vector<PropertyInfo> Cabinet::properties() const
{
    return {{.id = kIrFileProperty,
             .name = "Impulse Response",
             .kind = PropertyInfo::Kind::File,
             .fileExtensions = "wav",
             .activatedBy = "source",
             .activationValue = float(Source::File)}};
}

std::string Cabinet::property(std::string_view id) const
{
    return id == kIrFileProperty ? irFile : std::string();
}

Status Cabinet::setProperty(std::string_view id, const std::string& value)
{
    if (id != kIrFileProperty)
        return ModuleBase::setProperty(id, value);
    irFile = value;
    if (!irFile.empty() && sampleRate > 0) // otherwise prepare() loads it
        loader.loadAsync(mailbox, irFile, sampleRate);
    return Status::success();
}

std::string Cabinet::status() const
{
    switch (irFile.empty() ? IrMailbox::State::Empty : mailbox->state())
    {
        case IrMailbox::State::Loading: return "Loading the impulse response ...";
        case IrMailbox::State::Failed: return mailbox->error();
        default: return {};
    }
}

void Cabinet::housekeeping()
{
    mailbox->slot.collectGarbage();
}

void registerCabinet(ModuleRegistry& registry)
{
    registry.add<Cabinet>();
}

} // namespace gtr

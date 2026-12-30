// Plays a WAV file through the engine without a plugin host. Useful for listening, tests and comparisons.
#include "gtr/Engine.h"
#include "gtr/ir/WavFile.h"
#include "gtr/state/RigTemplates.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace
{

int fail(const std::string& message)
{
    std::fprintf(stderr, "%s\n", message.c_str());
    return 1;
}

constexpr const char* kUsage = R"(Usage: guitar_render [options]

  --in FILE               guitar signal as WAV
  --out FILE              result as WAV, 32 bit float
  --preset FILE           preset as JSON, otherwise the default rig
  --template ID           built-in template: morning_glass, velvet_ember,
                          black_anvil or comet_trail
  --set ADDRESS=VALUE     change a parameter, for example --set preamp_a/volume=7
  --ir NODE=FILE          load an impulse response into a cabinet
  --bus N                 output bus to write, 0 is the main bus
  --save-preset FILE      write the resulting preset
  --list                  print all parameters with their values)";

} // namespace

int main(int argc, char** argv)
{
    gtr::ModuleRegistry registry;
    gtr::registerBuiltinModules(registry);
    gtr::Engine engine(registry);

    std::string inputPath, outputPath, presetToSave;
    int bus = 0;
    bool list = false;
    for (int i = 1; i < argc; ++i)
    {
        const std::string option = argv[i];
        if (option == "--list")
        {
            list = true;
            continue;
        }
        if (i + 1 >= argc)
            return fail(kUsage);
        const std::string value = argv[++i];
        const auto equals = value.find('=');

        if (option == "--in")
            inputPath = value;
        else if (option == "--out")
            outputPath = value;
        else if (option == "--save-preset")
            presetToSave = value;
        else if (option == "--bus")
            bus = std::atoi(value.c_str());
        else if (option == "--preset")
        {
            gtr::Preset preset;
            auto status = gtr::loadPresetFile(value, preset);
            if (status)
                status = engine.loadPreset(preset);
            if (!status)
                return fail(status.error);
        }
        else if (option == "--template")
        {
            const auto* found = gtr::findRigTemplate(value);
            if (found == nullptr)
                return fail("There is no template \"" + value + "\"");
            if (const auto status = engine.setGraph(found->graph); !status)
                return fail(status.error);
        }
        else if (option == "--set" && equals != std::string::npos)
        {
            auto* parameter = engine.findParameter(value.substr(0, equals));
            if (parameter == nullptr)
                return fail("There is no parameter \"" + value.substr(0, equals) + "\", see --list");
            parameter->setValue(std::atof(value.c_str() + equals + 1));
        }
        else if (option == "--ir" && equals != std::string::npos)
        {
            auto* cabinet = engine.module(value.substr(0, equals));
            auto* source = engine.findParameter(value.substr(0, equals) + "/source");
            if (cabinet == nullptr || source == nullptr || !cabinet->setProperty("ir_file", value.substr(equals + 1)))
                return fail("\"" + value.substr(0, equals) + "\" is not a cabinet");
            source->setValue(1);
        }
        else
            return fail(kUsage);
    }

    if (list)
        for (const auto& entry : engine.parameters())
            std::printf("%-26s %-12s %s\n", entry.address.c_str(),
                        entry.parameter->info().format(entry.parameter->value()).c_str(), entry.label.c_str());
    if (!presetToSave.empty())
        if (const auto status = gtr::savePresetFile(presetToSave, engine.savePreset()); !status)
            return fail(status.error);
    if (inputPath.empty() && outputPath.empty())
        return list || !presetToSave.empty() ? 0 : fail(kUsage);
    if (inputPath.empty() || outputPath.empty() || bus < 0 || bus >= gtr::kNumOutputBuses)
        return fail(kUsage);

    gtr::WavData input;
    if (const auto status = gtr::readWavFile(inputPath, input); !status)
        return fail(status.error);
    engine.prepare(input.sampleRate);

    // Run on until the last sample has left the engine, then remove the latency
    const auto latency = size_t(engine.latencySamples());
    for (auto& channel : input.channels)
        channel.resize(channel.size() + latency, 0.0f);
    std::vector<const float*> inputs;
    for (const auto& channel : input.channels)
        inputs.push_back(channel.data());

    gtr::WavData output{input.sampleRate, {2, std::vector<float>(input.numFrames())}};
    std::vector<float*> outputs(size_t(gtr::kNumOutputBuses * 2), nullptr);
    outputs[size_t(bus * 2)] = output.channels[0].data();
    outputs[size_t(bus * 2 + 1)] = output.channels[1].data();
    engine.process(inputs.data(), int(inputs.size()), outputs.data(), int(outputs.size()), int(input.numFrames()));
    for (auto& channel : output.channels)
        channel.erase(channel.begin(), channel.begin() + std::ptrdiff_t(latency));

    if (const auto status = gtr::writeWavFile(outputPath, output); !status)
        return fail(status.error);
    return 0;
}

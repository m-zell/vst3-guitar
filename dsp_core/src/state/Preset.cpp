#include "gtr/state/Preset.h"

#include "Files.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <sstream>

namespace gtr
{

namespace
{

using Json = nlohmann::ordered_json;

constexpr const char* kFormat = "vst3-guitar.preset";
constexpr int kVersion = 1;

Json stateToJson(const ModuleState& state)
{
    Json json;
    json["parameters"] = Json::object();
    for (const auto& [id, value] : state.parameters)
        json["parameters"][id] = value;
    if (!state.properties.empty())
        json["properties"] = state.properties;
    return json;
}

ModuleState stateFromJson(const Json& json)
{
    ModuleState state;
    if (json.contains("parameters"))
        state.parameters = json.at("parameters").get<std::map<std::string, double>>();
    if (json.contains("properties"))
        state.properties = json.at("properties").get<std::map<std::string, std::string>>();
    return state;
}

} // namespace

std::string presetToJson(const Preset& preset)
{
    Json json;
    json["format"] = kFormat;
    json["version"] = kVersion;
    json["name"] = preset.name;
    if (!preset.rigTemplate.empty())
        json["template"] = preset.rigTemplate;
    if (preset.modified)
        json["modified"] = true;
    json["input"] = stateToJson(preset.input);
    json["tuner"] = stateToJson(preset.tuner);
    json["output"] = stateToJson(preset.output);

    auto& nodes = json["graph"]["nodes"] = Json::array();
    for (const auto& node : preset.graph.nodes())
    {
        Json entry;
        entry["id"] = node.id;
        entry["type"] = node.type;
        if (!node.label.empty())
            entry["label"] = node.label;
        entry["bypassed"] = node.bypassed;
        entry.update(stateToJson(node.state));
        nodes.push_back(std::move(entry));
    }
    auto& connections = json["graph"]["connections"] = Json::array();
    for (const auto& connection : preset.graph.connections())
        connections.push_back({{"from", connection.from}, {"to", connection.to}});

    json["host_slots"] = preset.hostSlots;
    // A path can contain bytes that are not UTF-8. Replacing them is better than losing the whole project
    return json.dump(2, ' ', false, Json::error_handler_t::replace);
}

Status presetFromJson(const std::string& text, Preset& result)
{
    try
    {
        const auto json = Json::parse(text);
        if (json.value("format", std::string()) != kFormat)
            return Status::failure("This is not a preset of this plugin");
        if (json.at("version").get<int>() > kVersion)
            return Status::failure("The preset was saved by a newer version of this plugin");

        Preset preset;
        preset.name = json.value("name", std::string());
        preset.rigTemplate = json.value("template", std::string());
        preset.modified = json.value("modified", false);
        if (json.contains("input"))
            preset.input = stateFromJson(json.at("input"));
        if (json.contains("tuner"))
            preset.tuner = stateFromJson(json.at("tuner"));
        if (json.contains("output"))
            preset.output = stateFromJson(json.at("output"));
        for (const auto& entry : json.at("graph").at("nodes"))
        {
            auto& node = preset.graph.addNode(entry.at("id").get<std::string>(), entry.at("type").get<std::string>(),
                                              entry.value("label", std::string()));
            node.bypassed = entry.value("bypassed", false);
            node.state = stateFromJson(entry);
        }
        for (const auto& entry : json.at("graph").at("connections"))
            preset.graph.connect(entry.at("from").get<std::string>(), entry.at("to").get<std::string>());
        preset.hostSlots = json.value("host_slots", std::vector<std::string>());
        result = std::move(preset);
        return Status::success();
    }
    catch (const Json::exception& exception)
    {
        return Status::failure(std::string("The preset is damaged: ") + exception.what());
    }
}

Status savePresetFile(const std::string& path, const Preset& preset)
{
    return writeTextFile(path, presetToJson(preset) + "\n");
}

Status writeTextFile(const std::string& path, const std::string& text)
{
    const auto target = pathFromUtf8(path), temporary = pathFromUtf8(path + ".tmp");
    const auto failure = Status::failure("Cannot write \"" + path + "\"");
    std::error_code error;
    {
        std::ofstream file(temporary, std::ios::binary);
        if (!(file << text) || !file.flush())
        {
            file.close();
            std::filesystem::remove(temporary, error);
            return failure;
        }
    }
    std::filesystem::rename(temporary, target, error);
    if (!error)
        return Status::success();
    std::filesystem::remove(temporary, error);
    return failure;
}

Status loadPresetFile(const std::string& path, Preset& result)
{
    std::ifstream file(pathFromUtf8(path), std::ios::binary);
    if (!file)
        return Status::failure("Cannot open \"" + path + "\"");
    std::stringstream text;
    text << file.rdbuf();
    return presetFromJson(text.str(), result);
}

Preset makeDefaultPreset()
{
    Preset preset;
    preset.name = "Default";
    auto& graph = preset.graph;

    graph.addNode("overdrive", "effect.overdrive").bypassed = true;
    graph.addNode("distortion", "effect.distortion").bypassed = true;
    graph.addNode("preamp_a", "preamp.american_clean", "Preamp A");
    graph.addNode("chorus", "effect.chorus").bypassed = true;
    graph.addNode("flanger", "effect.flanger").bypassed = true;
    graph.addNode("power_a", "power.american_clean", "Power A");
    graph.addNode("cab_a", "cab.speaker", "Cabinet A");
    graph.addNode("path_a", "utility.path", "Path A");
    graph.addNode("preamp_b", "preamp.modern_high_gain", "Preamp B");
    graph.addNode("power_b", "power.modern_high_gain", "Power B");
    graph.addNode("cab_b", "cab.speaker", "Cabinet B").state.parameters["enclosure"] = 3; // 4x12
    graph.addNode("path_b", "utility.path", "Path B").state.parameters["mute"] = 1;
    graph.addNode("path_direct", "utility.path", "Direct Path").state.parameters["mute"] = 1;
    // Added last, so that the modules above keep their host parameters. In the loop the gate also silences what the
    // preamp makes of the noise
    graph.addNode("gate", "effect.noise_gate").bypassed = true;
    graph.addNode("gate_b", "effect.noise_gate", "Noise Gate B");

    graph.connectChain({AudioGraph::kInput, "gate", "overdrive", "distortion"});
    graph.connectChain({"distortion", "preamp_a", "chorus", "flanger", "power_a", "cab_a", "path_a", AudioGraph::kMainOutput});
    graph.connectChain({"distortion", "preamp_b", "gate_b", "power_b", "cab_b", "path_b", AudioGraph::kMainOutput});
    graph.connectChain({"distortion", "path_direct", AudioGraph::kMainOutput});
    graph.connect("path_a", AudioGraph::outputId(1));
    graph.connect("path_b", AudioGraph::outputId(2));
    graph.connect(AudioGraph::kInput, AudioGraph::outputId(3));
    return preset;
}

const std::vector<std::string>& parametersAddedLater()
{
    // Only add to the end. Every line has a fixed slot, the first one the last that is free
    static const std::vector<std::string> addresses{
        "gate/hysteresis",   "gate/mute_detection",   "gate/mute_drop",   "gate/mute_memory",
        "gate_b/hysteresis", "gate_b/mute_detection", "gate_b/mute_drop", "gate_b/mute_memory",
    };
    return addresses;
}

} // namespace gtr

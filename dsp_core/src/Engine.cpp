#include "gtr/Engine.h"

#include "gtr/core/ScopedNoDenormals.h"

#include <algorithm>
#include <cmath>
#include <exception>

namespace gtr
{

Engine::Engine(const ModuleRegistry& moduleRegistry) : registry(moduleRegistry)
{
    inputStorage.resize(kEngineBlockSize);
    leveledStorage.resize(kEngineBlockSize);
    for (auto& storage : outputStorage)
        storage.resize(kEngineBlockSize);
    if (!loadPreset(makeDefaultPreset()))
        (void)setGraph({});
    hostMap.pin();
}

void Engine::prepare(double newSampleRate)
{
    if (newSampleRate == sampleRate)
        return reset();
    sampleRate = newSampleRate;
    input.prepare(sampleRate, kEngineBlockSize);
    tuner.prepare(sampleRate, kEngineBlockSize);
    output.prepare(sampleRate, kEngineBlockSize);
    for (const auto& node : nodes)
        node->prepare(sampleRate);
    publishPlan();
    processor.collectGarbage();
    processor.prepare(sampleRate);
    processor.collectGarbage();
}

// ================= Audio thread =================

namespace
{

/** One broken value from another plugin would stay in the filters forever and silence the rig until the next reset. */
float repaired(float sample) noexcept
{
    constexpr float highest = 100.0f; // 40 dB above full scale, no guitar gets there
    return std::isfinite(sample) ? std::clamp(sample, -highest, highest) : 0.0f;
}

} // namespace

template <typename Sample>
void Engine::process(const Sample* const* inputs, int numInputs, Sample* const* outputs, int numOutputs, int numFrames) noexcept
{
    const ScopedNoDenormals noDenormals;
    if (const auto* plan = processor.current())
        applyHostValues(plan->hostParameters);

    for (int start = 0; start < numFrames; start += kEngineBlockSize)
    {
        const auto frames = std::min(kEngineBlockSize, numFrames - start);
        auto guitar = inputStorage.view(frames);
        for (int channel = 0; channel < kNumChannels; ++channel)
        {
            const auto* source = numInputs > 0 ? inputs[std::min(channel, numInputs - 1)] : nullptr;
            for (int i = 0; i < frames; ++i)
                guitar.channel(channel)[i] = source != nullptr ? repaired(float(source[start + i])) : 0.0f;
        }

        tuner.process(guitar);
        auto leveled = leveledStorage.view(frames);
        leveled.copyFrom(guitar);
        input.process(leveled);

        std::array<AudioBuffer, size_t(kNumOutputBuses)> buses;
        for (size_t bus = 0; bus < buses.size(); ++bus)
            buses[bus] = outputStorage[bus].view(frames);
        processor.process(leveled, guitar, buses);
        output.process(buses[0]);

        for (int channel = 0; channel < numOutputs; ++channel)
        {
            if (outputs[channel] == nullptr)
                continue;
            const auto bus = channel / kNumChannels;
            const auto* source = bus < kNumOutputBuses ? buses[size_t(bus)].channel(channel % kNumChannels) : nullptr;
            for (int i = 0; i < frames; ++i)
                outputs[channel][start + i] = source != nullptr ? Sample(source[i]) : Sample(0);
        }
    }
    processedBlocks.fetch_add(1, std::memory_order_relaxed);
}

template void Engine::process(const float* const*, int, float* const*, int, int) noexcept;
template void Engine::process(const double* const*, int, double* const*, int, int) noexcept;

void Engine::reset() noexcept
{
    input.reset();
    tuner.reset();
    output.reset();
    processor.reset();
}

void Engine::setHostValue(int slot, double normalized) noexcept
{
    if (slot < 0 || slot >= kNumHostSlots)
        return;
    auto& value = hostValues[size_t(slot)];
    value.normalized.store(float(normalized), std::memory_order_relaxed);
    value.changed.store(true, std::memory_order_release);
    anyHostValueChanged.store(true, std::memory_order_release);
}

void Engine::applyHostValues(const std::vector<Parameter*>& targets) noexcept
{
    if (!anyHostValueChanged.exchange(false, std::memory_order_acquire))
        return;
    for (size_t slot = 0; slot < targets.size(); ++slot)
        if (hostValues[slot].changed.exchange(false, std::memory_order_acquire) && targets[slot] != nullptr)
            targets[slot]->setNormalized(hostValues[slot].normalized.load(std::memory_order_relaxed));
}

// ================= Main thread =================

Status Engine::setGraph(const AudioGraph& graph)
{
    return install(graph, hostMap);
}

Status Engine::loadPreset(const Preset& preset)
{
    auto map = hostMap;
    map.restore(preset.hostSlots);
    auto status = install(preset.graph, std::move(map));
    if (status)
    {
        (void)input.loadState(preset.input);
        (void)tuner.loadState(preset.tuner);
        (void)output.loadState(preset.output);
    }
    return status;
}

Status Engine::install(const AudioGraph& graph, HostParameterMap map)
{
    if (auto status = graph.validate(registry); !status)
        return status;

    // Everything that can fail happens before the first change
    std::vector<std::shared_ptr<NodeRuntime>> newNodes;
    std::vector<bool> reused;
    try
    {
        const ModuleContext context{irLoader};
        for (const auto& wanted : graph.nodes())
        {
            const auto existing = std::find_if(nodes.begin(), nodes.end(), [&](const auto& node)
                                               { return node->id == wanted.id && node->module->info().typeId == wanted.type; });
            reused.push_back(existing != nodes.end());
            if (existing != nodes.end())
            {
                newNodes.push_back(*existing);
                continue;
            }
            auto audioModule = registry.create(wanted.type, context);
            if (audioModule == nullptr)
                return Status::failure("The module type \"" + wanted.type + "\" could not be created");
            auto node = std::make_shared<NodeRuntime>(wanted.id, std::move(audioModule));
            node->bypass.setValue(wanted.bypassed);
            (void)node->module->loadState(wanted.state);
            if (sampleRate > 0)
                node->prepare(sampleRate);
            newNodes.push_back(std::move(node));
        }
    }
    catch (const std::exception& exception)
    {
        return Status::failure(std::string("The graph could not be built: ") + exception.what());
    }

    for (size_t i = 0; i < newNodes.size(); ++i)
        if (reused[i])
        {
            newNodes[i]->bypass.setValue(graph.nodes()[i].bypassed);
            (void)newNodes[i]->module->loadState(graph.nodes()[i].state);
        }

    // Without a change of the routing the plan that plays now stays valid. The modules glide to their new settings,
    // which is smoother than the short fade between two plans
    const auto sameRouting = newNodes == nodes && graph.connections() == description.connections();
    const auto previousTargets = slotTargets;

    description = graph;
    nodes = std::move(newNodes);
    rebuildEntries(map);
    hostMap = std::move(map);
    if (!sameRouting || slotTargets != previousTargets)
        publishPlan();
    return Status::success();
}

void Engine::rebuildEntries(HostParameterMap& map)
{
    entries.clear();
    const auto addAll = [this](const std::string& nodeId, const std::string& label, ParameterSet& set)
    {
        for (const auto& parameter : set)
            entries.push_back(
                {nodeId + "/" + parameter->info().id, label + " " + parameter->info().name, nodeId, parameter.get(), -1});
    };

    addAll(kTunerId, tuner.info().name, tuner.parameters());
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        auto& node = *nodes[i];
        const auto& wanted = description.nodes()[i].label;
        const auto& label = wanted.empty() ? node.module->info().name : wanted;
        entries.push_back({node.id + "/bypass", label + " Bypass", node.id, &node.bypass, -1});
        addAll(node.id, label, node.module->parameters());
    }

    std::vector<std::string> addresses;
    for (const auto& entry : entries)
        addresses.push_back(entry.address);
    auto slots = map.assign(addresses);
    addAll(kOutputId, output.info().name, output.parameters());
    slots.push_back(kOutputLevelSlot);
    addAll(kInputId, input.info().name, input.parameters());
    slots.push_back(kInputLevelSlot);
    slotTargets.assign(size_t(kNumHostSlots), nullptr);
    for (size_t i = 0; i < entries.size(); ++i)
    {
        entries[i].slot = slots[i];
        if (slots[i] >= 0)
            slotTargets[size_t(slots[i])] = entries[i].parameter;
    }
}

void Engine::publishPlan()
{
    if (sampleRate <= 0)
        return;
    auto plan = std::make_unique<ExecutionPlan>(description, nodes);
    plan->hostParameters = slotTargets;
    latency = plan->latencySamples();
    processor.publish(std::move(plan));
}

AudioGraph Engine::graph() const
{
    auto result = description;
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        result.nodes()[i].bypassed = nodes[i]->bypass.value() >= 0.5f;
        result.nodes()[i].state = nodes[i]->module->saveState();
    }
    return result;
}

Preset Engine::savePreset(std::string name) const
{
    return {std::move(name), tuner.saveState(), graph(), hostMap.save(), {}, false, output.saveState(), input.saveState()};
}

Parameter* Engine::findParameter(std::string_view address) const noexcept
{
    for (const auto& entry : entries)
        if (entry.address == address)
            return entry.parameter;
    return nullptr;
}

IAudioModule* Engine::module(std::string_view nodeId) const noexcept
{
    for (const auto& node : nodes)
        if (node->id == nodeId)
            return node->module.get();
    return nullptr;
}

void Engine::housekeeping()
{
    processor.collectGarbage();
    for (const auto& node : nodes)
        node->module->housekeeping();

    // While audio is running, only the audio thread applies host values, so that no older value can win a race
    const auto blocks = processedBlocks.load(std::memory_order_relaxed);
    if (blocks == blocksAtLastHousekeeping)
        applyHostValues(slotTargets);
    blocksAtLastHousekeeping = blocks;
}

} // namespace gtr

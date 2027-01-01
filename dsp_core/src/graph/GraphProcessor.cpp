#include "gtr/graph/GraphProcessor.h"

#include <algorithm>
#include <utility>

namespace gtr
{

// ================= NodeRuntime =================

NodeRuntime::NodeRuntime(std::string nodeId, std::unique_ptr<IAudioModule> audioModule)
    : id(std::move(nodeId)), module(std::move(audioModule)), bypass(ParameterInfo::toggle("bypass", "Bypass", false))
{
}

void NodeRuntime::prepare(double sampleRate)
{
    module->prepare(sampleRate, kEngineBlockSize);
    dryDelay.prepare(module->latencySamples());
    dryStorage.resize(kEngineBlockSize);
    wetMix.prepare(sampleRate, 0.01);
    sleeping = false;
}

void NodeRuntime::reset() noexcept
{
    module->reset();
    dryDelay.reset();
    wetMix.restart();
    sleeping = false;
}

void NodeRuntime::process(AudioBuffer& buffer, const AudioBuffer& guitar) noexcept
{
    const auto bypassed = bypass.value() >= 0.5f;
    wetMix.setTarget(bypassed ? 0.0f : 1.0f);

    const auto dry = dryStorage.view(buffer.numFrames());
    dryDelay.process(buffer, dry);
    const auto silent = bypassed && !wetMix.isMoving();
    if (sleeping && !silent)
        module->reset(); // forget what was left over when it fell asleep
    sleeping = silent;
    module->listen(guitar);
    if (silent)
        return buffer.copyFrom(dry);

    module->process(buffer);
    if (!wetMix.isMoving())
        return;
    for (int i = 0; i < buffer.numFrames(); ++i)
    {
        const auto wet = wetMix.next();
        for (int channel = 0; channel < kNumChannels; ++channel)
        {
            auto& sample = buffer.channel(channel)[i];
            const auto direct = dry.channel(channel)[i];
            sample = direct + wet * (sample - direct);
        }
    }
}

// ================= ExecutionPlan =================

ExecutionPlan::ExecutionPlan(const AudioGraph& graph, const Nodes& nodes)
{
    const auto order = graph.processingOrder();
    std::vector<int> stepOfNode(nodes.size(), 0);
    for (size_t i = 0; i < order.size(); ++i)
        stepOfNode[size_t(order[i])] = int(i);

    const auto sourcesOf = [&](std::string_view target)
    {
        std::vector<Source> sources;
        for (const auto& connection : graph.connections())
        {
            if (connection.to != target)
                continue;
            auto step = kFromInput;
            for (size_t i = 0; i < nodes.size(); ++i)
                if (graph.nodes()[i].id == connection.from)
                    step = stepOfNode[i];
            sources.push_back({step, {}});
        }
        return sources;
    };
    const auto latencyOf = [&](const Source& source)
    { return source.step == kFromInput ? 0 : steps[size_t(source.step)].latency; };
    const auto align = [&](std::vector<Source>& sources, int target)
    {
        for (auto& source : sources)
            source.alignment.prepare(target - latencyOf(source));
    };
    const auto latest = [&](const std::vector<Source>& sources)
    {
        int result = 0;
        for (const auto& source : sources)
            result = std::max(result, latencyOf(source));
        return result;
    };

    for (const auto index : order)
    {
        Step step;
        step.node = nodes[size_t(index)];
        step.sources = sourcesOf(graph.nodes()[size_t(index)].id);
        step.storage.resize(kEngineBlockSize);
        const auto arrival = latest(step.sources);
        align(step.sources, arrival);
        step.latency = arrival + step.node->module->latencySamples();
        steps.push_back(std::move(step));
    }

    for (int bus = 0; bus < kNumOutputBuses; ++bus)
    {
        outputSources[size_t(bus)] = sourcesOf(AudioGraph::outputId(bus));
        latency = std::max(latency, latest(outputSources[size_t(bus)]));
    }
    for (auto& sources : outputSources)
        align(sources, latency);
    alignmentBuffer.resize(kEngineBlockSize);
}

void ExecutionPlan::gather(std::vector<Source>& sources, const AudioBuffer& input, const AudioBuffer& destination) noexcept
{
    if (sources.empty())
        return destination.clear();
    const auto aligned = alignmentBuffer.view(destination.numFrames());
    for (size_t i = 0; i < sources.size(); ++i)
    {
        auto& source = sources[i];
        const auto signal = source.step == kFromInput ? input : steps[size_t(source.step)].storage.view(destination.numFrames());
        if (i == 0)
            source.alignment.process(signal, destination);
        else
        {
            source.alignment.process(signal, aligned);
            destination.addFrom(aligned);
        }
    }
}

void ExecutionPlan::process(const AudioBuffer& input, const AudioBuffer& guitar,
                            const std::array<AudioBuffer, kNumOutputBuses>& outputs) noexcept
{
    for (auto& step : steps)
    {
        auto buffer = step.storage.view(input.numFrames());
        gather(step.sources, input, buffer);
        step.node->process(buffer, guitar);
    }
    for (size_t bus = 0; bus < outputs.size(); ++bus)
        gather(outputSources[bus], input, outputs[bus]);
}

void ExecutionPlan::reset() noexcept
{
    for (auto& step : steps)
    {
        step.node->reset();
        for (auto& source : step.sources)
            source.alignment.reset();
    }
    for (auto& sources : outputSources)
        for (auto& source : sources)
            source.alignment.reset();
}

// ================= GraphProcessor =================

GraphProcessor::~GraphProcessor()
{
    delete plan;
}

void GraphProcessor::prepare(double sampleRate)
{
    takeOver();
    settling = 0;
    fade.prepare(sampleRate, 0.004);
    fade.setTarget(1);
}

void GraphProcessor::takeOver() noexcept
{
    if (auto* fresh = slot.acquire())
        slot.retire(std::exchange(plan, fresh));
}

void GraphProcessor::process(const AudioBuffer& input, const AudioBuffer& guitar,
                             const std::array<AudioBuffer, kNumOutputBuses>& outputs) noexcept
{
    if (slot.hasPending())
    {
        if (plan != nullptr)
            fade.setTarget(0);
        if (plan == nullptr)
            takeOver();
        else if (!fade.isMoving() && fade.value() == 0.0f)
        {
            takeOver();
            settling = plan->latencySamples(); // until its delays are filled, some paths are missing
        }
    }
    if (!slot.hasPending() && settling <= 0)
        fade.setTarget(1);

    if (plan == nullptr)
    {
        for (const auto& output : outputs)
            output.clear();
        return;
    }
    plan->process(input, guitar, outputs);
    settling = std::max(0, settling - input.numFrames());
    if (!fade.isMoving() && fade.value() == 1.0f)
        return;
    for (int i = 0; i < input.numFrames(); ++i)
    {
        const auto gain = fade.next();
        for (const auto& output : outputs)
        {
            output.channel(0)[i] *= gain;
            output.channel(1)[i] *= gain;
        }
    }
}

void GraphProcessor::reset() noexcept
{
    if (plan != nullptr)
        plan->reset();
}

} // namespace gtr

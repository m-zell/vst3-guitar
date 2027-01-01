#pragma once

#include "gtr/core/AudioBuffer.h"
#include "gtr/core/IAudioModule.h"
#include "gtr/core/RealtimeSlot.h"
#include "gtr/dsp/DelayLine.h"
#include "gtr/dsp/Smoothing.h"
#include "gtr/graph/AudioGraph.h"

#include <array>
#include <memory>
#include <vector>

namespace gtr
{

/** Longest block inside the engine. Host blocks of any size are cut into such pieces, which keeps the buffers in the
    processor cache and lets controls move in small steps. */
inline constexpr int kEngineBlockSize = 64;

/**
    A module together with its bypass. Consecutive execution plans share it, so a module keeps sounding while the
    graph around it changes.
*/
class NodeRuntime
{
public:
    NodeRuntime(std::string nodeId, std::unique_ptr<IAudioModule> audioModule);

    void prepare(double sampleRate);
    void reset() noexcept;
    /** `guitar` is the input of the whole graph. */
    void process(AudioBuffer& buffer, const AudioBuffer& guitar) noexcept;

    const std::string id;
    const std::unique_ptr<IAudioModule> module;
    Parameter bypass;

private:
    FixedDelay dryDelay; ///< A bypassed module still delays, otherwise parallel paths would drift apart.
    AudioBufferStorage dryStorage;
    LinearRamp wetMix;
    bool sleeping = false;
};

/**
    A graph in executable form: a list of steps with fixed buffers and compensated delays. Built on the main thread,
    run by the audio thread.
*/
class ExecutionPlan
{
public:
    using Nodes = std::vector<std::shared_ptr<NodeRuntime>>;

    /** `nodes` are in the order of graph.nodes(), already prepared. The graph must be valid. */
    ExecutionPlan(const AudioGraph& graph, const Nodes& nodes);

    void process(const AudioBuffer& input, const AudioBuffer& guitar,
                 const std::array<AudioBuffer, kNumOutputBuses>& outputs) noexcept;
    void reset() noexcept;

    /** All outputs arrive with this delay. */
    [[nodiscard]] int latencySamples() const noexcept { return latency; }

    /** Parameters by host slot, used by the Engine to deliver automation. Empty slots contain nullptr. */
    std::vector<Parameter*> hostParameters;

private:
    static constexpr int kFromInput = -1;

    struct Source
    {
        int step;
        FixedDelay alignment;
    };

    struct Step
    {
        std::shared_ptr<NodeRuntime> node;
        std::vector<Source> sources;
        AudioBufferStorage storage;
        int latency = 0;
    };

    void gather(std::vector<Source>& sources, const AudioBuffer& input, const AudioBuffer& destination) noexcept;

    std::vector<Step> steps;
    std::array<std::vector<Source>, kNumOutputBuses> outputSources;
    AudioBufferStorage alignmentBuffer;
    int latency = 0;
};

/**
    Runs the current execution plan and changes to a new one without allocating, locking or clicking: the output fades
    out for a few milliseconds, the plans are swapped and the output fades in again
    as soon as the delays of the new plan are filled.
*/
class GraphProcessor
{
public:
    ~GraphProcessor();

    /** Only while no audio is processed. */
    void prepare(double sampleRate);

    /** Main thread. The audio thread takes the plan over at its next block. */
    void publish(std::unique_ptr<ExecutionPlan> next) { slot.publish(std::move(next)); }
    void collectGarbage() { slot.collectGarbage(); }

    /** Audio thread. Up to kEngineBlockSize frames. The outputs are overwritten. The modules listen to `guitar`, which
        is the input before its level was changed. */
    void process(const AudioBuffer& input, const AudioBuffer& guitar,
                 const std::array<AudioBuffer, kNumOutputBuses>& outputs) noexcept;
    void reset() noexcept;

    /** Audio thread: the plan that plays now. */
    [[nodiscard]] ExecutionPlan* current() const noexcept { return plan; }

private:
    void takeOver() noexcept;

    RealtimeSlot<ExecutionPlan> slot;
    ExecutionPlan* plan = nullptr;
    LinearRamp fade;
    int settling = 0; ///< Frames until the delays of a new plan are filled. It stays silent for so long.
};

} // namespace gtr

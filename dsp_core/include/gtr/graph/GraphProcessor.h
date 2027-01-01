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
    /** Takes a module into use. prepare() must follow before the first block.
        @param nodeId      GraphNode::id.
        @param audioModule Belongs to this object from now on. */
    NodeRuntime(std::string nodeId, std::unique_ptr<IAudioModule> audioModule);

    /** Prepares the module for blocks of kEngineBlockSize and its bypass.
        @param sampleRate In hertz. */
    void prepare(double sampleRate);
    /** Forgets all past audio of the module and of the bypass. */
    void reset() noexcept;
    /** Processes one block, or passes it on with the same delay while the module is bypassed.
        @param buffer Up to kEngineBlockSize frames. Changes in place.
        @param guitar The input of the whole graph for IAudioModule::listen(). As many frames.
        @par Thread
        Audio thread. */
    void process(AudioBuffer& buffer, const AudioBuffer& guitar) noexcept;

    const std::string id;                       ///< GraphNode::id.
    const std::unique_ptr<IAudioModule> module; ///< Never nullptr.
    Parameter bypass;                           ///< Every module gets this switch from the engine and needs none of its own.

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
    using Nodes = std::vector<std::shared_ptr<NodeRuntime>>; ///< The modules, shared with other plans.

    /** Allocates all buffers and calculates the delays.
        @param graph Must be valid, see AudioGraph::validate().
        @param nodes In the order of graph.nodes(), already prepared. */
    ExecutionPlan(const AudioGraph& graph, const Nodes& nodes);

    /** Processes one block.
        @param input   Up to kEngineBlockSize frames.
        @param guitar  The input before its level was changed. As many frames.
        @param outputs One buffer per bus. Overwritten, also those without a connection.
        @par Thread
        Audio thread. */
    void process(const AudioBuffer& input, const AudioBuffer& guitar,
                 const std::array<AudioBuffer, kNumOutputBuses>& outputs) noexcept;
    /** Forgets all past audio of the modules and the delays. */
    void reset() noexcept;

    /** The delay of all outputs.
        @return Samples. */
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

    /** Takes a waiting plan over and sets the length of the fades. Only while no audio is processed.
        @param sampleRate In hertz. */
    void prepare(double sampleRate);

    /** Hands over a new plan. The audio thread changes to it at its next block.
        @param next Belongs to the processor from now on.
        @par Thread
        Main thread. */
    void publish(std::unique_ptr<ExecutionPlan> next) { slot.publish(std::move(next)); }
    /** Deletes the plans that are no longer played.
        @par Thread
        Main thread. */
    void collectGarbage() { slot.collectGarbage(); }

    /** Processes one block.
        @param input   Up to kEngineBlockSize frames.
        @param guitar  The input before its level was changed, for the modules that listen to it. As many frames.
        @param outputs One buffer per bus. Overwritten.
        @par Thread
        Audio thread. */
    void process(const AudioBuffer& input, const AudioBuffer& guitar,
                 const std::array<AudioBuffer, kNumOutputBuses>& outputs) noexcept;
    /** Forgets all past audio of the current plan. */
    void reset() noexcept;

    /** The plan that plays now.
        @return nullptr before the first one.
        @par Thread
        Audio thread. */
    [[nodiscard]] ExecutionPlan* current() const noexcept { return plan; }

private:
    void takeOver() noexcept;

    RealtimeSlot<ExecutionPlan> slot;
    ExecutionPlan* plan = nullptr;
    LinearRamp fade;
    int settling = 0; ///< Frames until the delays of a new plan are filled. It stays silent for so long.
};

} // namespace gtr

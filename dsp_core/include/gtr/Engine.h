#pragma once

#include "gtr/core/ModuleRegistry.h"
#include "gtr/dsp/LevelStage.h"
#include "gtr/dsp/Tuner.h"
#include "gtr/graph/AudioGraph.h"
#include "gtr/graph/GraphProcessor.h"
#include "gtr/ir/IRLoader.h"
#include "gtr/state/HostParameterMap.h"
#include "gtr/state/Preset.h"

#include <array>
#include <atomic>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace gtr
{

/** A parameter of the input, the tuner, a node or the master output, together with the place where hosts and editors find it. */
struct ParameterEntry
{
    std::string address; ///< "node/parameter", for example "preamp_a/treble".
    std::string label;   ///< For lists in which the module is not visible, for example "Amp A Treble".
    std::string nodeId;  ///< Or Engine::kInputId, Engine::kTunerId, Engine::kOutputId.
    Parameter* parameter = nullptr;
    int slot = -1; ///< Host parameter, see HostParameterMap. -1 if all are in use.
};

/**
    The complete signal chain: tuner, input level, graph, master output. A plugin wrapper needs nothing but this class.

    prepare() must not run at the same time as process(). Everything else on the main thread may run while audio is
    playing. process(), reset() and setHostValue() never allocate, lock or wait.
*/
class Engine
{
public:
    /** The tuner is not part of the graph, but its parameters have addresses like all others. */
    static constexpr const char* kTunerId = "tuner";
    /** The same for the level between the tuner and the graph. */
    static constexpr const char* kInputId = AudioGraph::kInput;
    /** The same for the volume behind the main output of the graph. */
    static constexpr const char* kOutputId = AudioGraph::kMainOutput;

    static constexpr int kNumHostSlots = HostParameterMap::kNumSlots + 2;
    /** The master level has the last slot for itself. There it stays, however many parameters the default rig gets, and
        it did not move any other parameter when it was added. */
    static constexpr int kOutputLevelSlot = kNumHostSlots - 1;
    /** The input level came later and has the slot in front of it, for the same reason. */
    static constexpr int kInputLevelSlot = kNumHostSlots - 2;

    /** The registry must outlive the engine. Starts with makeDefaultPreset(), or with an empty graph if the registry
        does not know its modules. */
    explicit Engine(const ModuleRegistry& registry);

    // ---- While no audio is processed ----

    void prepare(double sampleRate);

    // ---- Audio thread ----

    /** Any block size. One or two input channels. Output channels come in pairs, one pair per bus, and may be
        nullptr. Missing buses are left out, surplus channels are cleared. Input and output may share memory. */
    template <typename Sample>
    void process(const Sample* const* inputs, int numInputs, Sample* const* outputs, int numOutputs, int numFrames) noexcept;
    void reset() noexcept;

    // ---- Any thread ----

    /** Changes the parameter behind a slot at the start of the next block. */
    void setHostValue(int slot, double normalized) noexcept;
    [[nodiscard]] Tuner::Reading tunerReading() const noexcept { return tuner.reading(); }
    /** The highest level of the main bus since the last call, see LevelStage::takePeaks(). */
    [[nodiscard]] auto takeOutputPeaks() noexcept { return output.takePeaks(); }
    /** The same for the guitar behind the input level. */
    [[nodiscard]] auto takeInputPeaks() noexcept { return input.takePeaks(); }

    // ---- Main thread ----

    /** Replaces the graph. Modules whose id and type stay the same continue to play, with the parameters from the new
        description. If only settings differ, the sound does not even fade. If the graph is not valid, nothing changes. */
    Status setGraph(const AudioGraph& graph);
    /** The current graph including the current state of all modules. */
    [[nodiscard]] AudioGraph graph() const;

    Status loadPreset(const Preset& preset);
    [[nodiscard]] Preset savePreset(std::string name = {}) const;

    [[nodiscard]] const std::vector<ParameterEntry>& parameters() const noexcept { return entries; }
    /** The slots of the input, the tuner, the default rig and the master output never change their meaning. */
    [[nodiscard]] bool isPinned(int slot) const noexcept
    {
        return hostMap.isPinned(slot) || slot == kInputLevelSlot || slot == kOutputLevelSlot;
    }
    [[nodiscard]] Parameter* findParameter(std::string_view address) const noexcept;
    /** Returns nullptr if there is no such node. Valid until the next change of the graph. */
    [[nodiscard]] IAudioModule* module(std::string_view nodeId) const noexcept;

    /** Changes with the graph, so tell the host after setGraph() and loadPreset(). */
    [[nodiscard]] int latencySamples() const noexcept { return latency; }
    [[nodiscard]] const ModuleRegistry& moduleRegistry() const noexcept { return registry; }
    [[nodiscard]] IRLoader& impulseLoader() noexcept { return irLoader; }

    /** Call it regularly, for example 20 times per second. Frees memory that the audio thread has handed back and
        applies host values while no audio is running. */
    void housekeeping();

private:
    Status install(const AudioGraph& graph, HostParameterMap map);
    void rebuildEntries(HostParameterMap& map);
    void publishPlan();
    void applyHostValues(const std::vector<Parameter*>& targets) noexcept;

    const ModuleRegistry& registry;
    IRLoader irLoader; // declared before the modules, which use it until they are destroyed
    InputLevel input;
    Tuner tuner;
    MasterOutput output;

    AudioGraph description;                          ///< Without up-to-date module states, see graph().
    std::vector<std::shared_ptr<NodeRuntime>> nodes; ///< In the order of description.nodes().
    HostParameterMap hostMap{parametersAddedLater()};
    std::vector<ParameterEntry> entries;
    std::vector<Parameter*> slotTargets;
    GraphProcessor processor;

    double sampleRate = 0;
    int latency = 0;

    struct HostValue
    {
        std::atomic<float> normalized{0};
        std::atomic<bool> changed{false};
    };
    std::array<HostValue, size_t(kNumHostSlots)> hostValues;
    std::atomic<bool> anyHostValueChanged{false};

    std::atomic<uint32_t> processedBlocks{0};
    uint32_t blocksAtLastHousekeeping = 0;

    AudioBufferStorage inputStorage, leveledStorage;
    std::array<AudioBufferStorage, size_t(kNumOutputBuses)> outputStorage;
};

} // namespace gtr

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
    std::string address;            ///< "node/parameter", for example "preamp_a/treble".
    std::string label;              ///< For lists in which the module is not visible, for example "Amp A Treble".
    std::string nodeId;             ///< Or Engine::kInputId, Engine::kTunerId, Engine::kOutputId.
    Parameter* parameter = nullptr; ///< Valid until the next change of the graph.
    int slot = -1;                  ///< Host parameter, see HostParameterMap. -1 if all are in use.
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

    static constexpr int kNumHostSlots = HostParameterMap::kNumSlots + 2; ///< Size of the list of parameters that a host sees.
    /** The master level has the last slot for itself. There it stays, however many parameters the default rig gets, and
        it did not move any other parameter when it was added. */
    static constexpr int kOutputLevelSlot = kNumHostSlots - 1;
    /** The input level came later and has the slot in front of it, for the same reason. */
    static constexpr int kInputLevelSlot = kNumHostSlots - 2;

    /** Starts with makeDefaultPreset(), or with an empty graph if the registry does not know its modules.
        @param registry Must be complete and outlive the engine. */
    explicit Engine(const ModuleRegistry& registry);

    // ---- While no audio is processed ----

    /** Gets everything ready to play. Call it before the first process() and never at the same time.
        @param sampleRate In hertz. */
    void prepare(double sampleRate);

    // ---- Audio thread ----

    /** Plays one block of any size. Input and output may share memory.
        @tparam Sample float or double.
        @param inputs     One pointer per channel.
        @param numInputs  1 or 2. A mono input feeds both sides.
        @param outputs    Channels in pairs, one pair per bus. Single ones may be nullptr. Surplus channels are cleared.
        @param numOutputs Number of output channels. Missing buses are left out.
        @param numFrames  Length of all channels.
        @par Thread
        Audio thread. */
    template <typename Sample>
    void process(const Sample* const* inputs, int numInputs, Sample* const* outputs, int numOutputs, int numFrames) noexcept;
    /** Forgets all past audio, for example when the host jumps to another place.
        @par Thread
        Audio thread. */
    void reset() noexcept;

    // ---- Any thread ----

    /** Changes the parameter behind a slot at the start of the next block.
        @param slot       ParameterEntry::slot. Others are ignored.
        @param normalized Position in the range of the parameter from 0 to 1.
        @par Thread
        Any. */
    void setHostValue(int slot, double normalized) noexcept;
    /** What the tuner hears.
        @return See Tuner::Reading::valid().
        @par Thread
        Any. */
    [[nodiscard]] Tuner::Reading tunerReading() const noexcept { return tuner.reading(); }
    /** The highest level of the main bus since the last call.
        @return See LevelStage::takePeaks().
        @par Thread
        Any, but always the same one. */
    [[nodiscard]] auto takeOutputPeaks() noexcept { return output.takePeaks(); }
    /** The highest level of the guitar behind the input level since the last call.
        @return See LevelStage::takePeaks().
        @par Thread
        Any, but always the same one. */
    [[nodiscard]] auto takeInputPeaks() noexcept { return input.takePeaks(); }

    // ---- Main thread ----

    /** Replaces the graph. Modules whose id and type stay the same continue to play, with the parameters from the new
        description. If only settings differ, the sound does not even fade.
        @param graph The new graph.
        @return A failure if the graph is not valid. Then nothing changes.
        @par Thread
        Main thread. */
    Status setGraph(const AudioGraph& graph);
    /** The current graph.
        @return A copy that includes the current state of all modules.
        @par Thread
        Main thread. */
    [[nodiscard]] AudioGraph graph() const;

    /** Replaces everything, including tuner, input level, master level and host slots.
        @param preset From savePreset() or a file.
        @return A failure if the graph of the preset is not valid. Then nothing changes.
        @par Thread
        Main thread. */
    Status loadPreset(const Preset& preset);
    /** Collects everything that a project has to store.
        @param name Preset::name.
        @return Input for presetToJson().
        @par Thread
        Main thread. */
    [[nodiscard]] Preset savePreset(std::string name = {}) const;

    /** All parameters of the input, the tuner, the modules and the master output. Hosts and editors need no other list.
        @return Valid until the next change of the graph.
        @par Thread
        Main thread. */
    [[nodiscard]] const std::vector<ParameterEntry>& parameters() const noexcept { return entries; }
    /** Whether a slot never changes its meaning. This is so for the input, the tuner, the default rig and the master output.
        @param slot ParameterEntry::slot.
        @return False for slots that modules from presets use. */
    [[nodiscard]] bool isPinned(int slot) const noexcept
    {
        return hostMap.isPinned(slot) || slot == kInputLevelSlot || slot == kOutputLevelSlot;
    }
    /** Looks up a parameter.
        @param address ParameterEntry::address, for example "preamp_a/treble".
        @return nullptr if there is none. Valid until the next change of the graph.
        @par Thread
        Main thread. */
    [[nodiscard]] Parameter* findParameter(std::string_view address) const noexcept;
    /** Access to a module, for example for its properties and status.
        @param nodeId GraphNode::id.
        @return nullptr if there is no such node. Valid until the next change of the graph.
        @par Thread
        Main thread. */
    [[nodiscard]] IAudioModule* module(std::string_view nodeId) const noexcept;

    /** The delay of the whole rig. Changes with the graph, so tell the host after setGraph() and loadPreset().
        @return Samples.
        @par Thread
        Main thread. */
    [[nodiscard]] int latencySamples() const noexcept { return latency; }
    /** The module types that can be used in a graph.
        @return The registry from the constructor. */
    [[nodiscard]] const ModuleRegistry& moduleRegistry() const noexcept { return registry; }
    /** The loader that the modules share.
        @return Lives as long as the engine. */
    [[nodiscard]] IRLoader& impulseLoader() noexcept { return irLoader; }

    /** Frees memory that the audio thread has handed back and applies host values while no audio is running. Call it
        regularly, for example 20 times per second.
        @par Thread
        Main thread. */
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

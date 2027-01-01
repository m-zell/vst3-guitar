#pragma once

#include "gtr/core/AudioBuffer.h"
#include "gtr/core/Parameter.h"
#include "gtr/core/Status.h"

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace gtr
{

class IRLoader;

enum class ModuleCategory
{
    Utility,
    Effect,
    Amplifier, ///< Complete, without an effects loop.
    Preamp,
    PowerAmp,
    Cabinet
};

/** Static facts about a module type, available without creating an instance. */
struct ModuleInfo
{
    std::string typeId; ///< Stable identifier used in presets, for example "effect.overdrive".
    std::string name;   ///< Label shown to the user.
    ModuleCategory category = ModuleCategory::Effect;

    // Only for a preamp that is one half of an amplifier. The connection between the halves is the effects loop
    std::string ampName = {};  ///< Label of the complete amplifier.
    std::string powerAmp = {}; ///< Type id of the other half.
};

/** A setting that is not a number, for example the path of a file. Editors build their controls from this list. */
struct PropertyInfo
{
    enum class Kind
    {
        Text,
        File
    };

    std::string id;
    std::string name;
    Kind kind = Kind::Text;
    std::string fileExtensions; ///< Only for Kind::File, separated by spaces, for example "wav".
};

/** Everything a module needs to be restored. The preset code turns it into JSON, modules never see JSON. */
struct ModuleState
{
    std::map<std::string, double> parameters;
    std::map<std::string, std::string> properties;
};

/** Services the engine offers to its modules. They outlive every module. */
struct ModuleContext
{
    IRLoader& irLoader;
};

/**
    The one interface behind every effect, amplifier, cabinet and utility.

    Threads:
    - prepare() runs while no audio is processed. It may allocate and read files.
    - listen(), process() and reset() run on the audio thread. They must not allocate, lock, wait or touch files.
    - setProperty(), status(), saveState(), loadState() and housekeeping() run on the main thread, also while process() is
      running. Values reach the audio thread through atomics or a RealtimeSlot, never through shared plain data.
*/
class IAudioModule
{
public:
    virtual ~IAudioModule() = default;

    [[nodiscard]] virtual const ModuleInfo& info() const noexcept = 0;

    /** Announces the sample rate and the largest block that process() will ever receive. Also resets the module. */
    virtual void prepare(double sampleRate, int maxBlockSize) = 0;

    /** The clean guitar as the audio interface delivers it, in front of the input level, for modules that react to the playing,
       such as a gate. Called on the audio thread before every process(), also while the module is bypassed, with the same number
       of frames. The guitar is not delayed to match the signal in process(), so it is early by the latency of the modules in
       front. */
    virtual void listen(const AudioBuffer& /*guitar*/) noexcept {}

    /** Replaces the content of the buffer with the processed signal. The buffer may be shorter than announced. */
    virtual void process(AudioBuffer& buffer) noexcept = 0;

    /** Forgets all past audio, such as filter states and delay lines. */
    virtual void reset() noexcept = 0;

    /** Delay of the main signal in samples. Must not change between two calls of prepare(), because the graph
        delays parallel paths by this amount to keep them in phase. */
    [[nodiscard]] virtual int latencySamples() const noexcept { return 0; }

    [[nodiscard]] virtual ParameterSet& parameters() noexcept = 0;
    [[nodiscard]] virtual const ParameterSet& parameters() const noexcept = 0;

    [[nodiscard]] virtual std::vector<PropertyInfo> properties() const { return {}; }
    [[nodiscard]] virtual std::string property(std::string_view) const { return {}; }
    virtual Status setProperty(std::string_view id, const std::string& value);

    /** One line for the user about work in the background, such as a file that is loading or could not be read. */
    [[nodiscard]] virtual std::string status() const { return {}; }

    [[nodiscard]] virtual ModuleState saveState() const;

    /** Parameters missing from the state return to their defaults, unknown ones are ignored. A problem with a
        property, such as a missing file, is reported but leaves the module usable. */
    virtual Status loadState(const ModuleState& state);

    /** Called regularly on the main thread, for example to free memory that the audio thread has handed back. */
    virtual void housekeeping() {}
};

/** Implements the bookkeeping, so that a module only has to add its parameters and its sound. */
class ModuleBase : public IAudioModule
{
public:
    explicit ModuleBase(const ModuleInfo& moduleInfo) : description(moduleInfo) {}
    ModuleBase(const ModuleBase&) = delete;
    ModuleBase& operator=(const ModuleBase&) = delete;

    [[nodiscard]] const ModuleInfo& info() const noexcept override { return description; }
    [[nodiscard]] ParameterSet& parameters() noexcept override { return parameterSet; }
    [[nodiscard]] const ParameterSet& parameters() const noexcept override { return parameterSet; }

protected:
    const Parameter& add(ParameterInfo parameterInfo) { return parameterSet.add(std::move(parameterInfo)); }

private:
    const ModuleInfo description;
    ParameterSet parameterSet;
};

} // namespace gtr

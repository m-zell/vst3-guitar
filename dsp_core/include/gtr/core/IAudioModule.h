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

/**
    What a module is in the signal flow. The editor derives menus, colours and the places that suit a module from it
    (see gtr::placement), so a new module of an existing category needs no changes anywhere else.
*/
enum class ModuleCategory
{
    Utility,   ///< Can be anywhere, for example a level control.
    Effect,    ///< Anywhere but between a power amp and its cabinet.
    Amplifier, ///< Complete, without an effects loop.
    Preamp,    ///< First half of an amplifier. Needs a power amp behind it.
    PowerAmp,  ///< Second half of an amplifier. Drives a cabinet.
    Cabinet    ///< Speaker and microphone. Needs a power amp in front of it.
};

/** Static facts about a module type, available without creating an instance. */
struct ModuleInfo
{
    /** Stable identifier used in projects and presets, for example "effect.overdrive". Never change it after a release. The
        part behind the last dot becomes the id of a new node, so it consists of lower case letters, digits and "_". */
    std::string typeId;
    std::string name;                                 ///< Label shown to the user.
    ModuleCategory category = ModuleCategory::Effect; ///< Decides about menus, colour and suitable places.
    /** Place in the menus among the modules of the same category. Lower numbers come first, equal ones in alphabetical order.
        The effects of this repository leave gaps, so that others fit in between. */
    int menuPosition = 1000;

    /** Label of the complete amplifier. Only for a preamp that is one half of it. The connection between the halves is the
        effects loop. */
    std::string ampName = {};
    std::string powerAmp = {}; ///< Type id of the other half. Only for a preamp, together with `ampName`.
};

/**
    A setting that is not a number, for example the path of a file.

    Editors build their controls from this list and presets store the values, so a module only has to describe its
    properties in IAudioModule::properties().
*/
struct PropertyInfo
{
    /** Decides which control the editor shows. */
    enum class Kind
    {
        Text, ///< A text field.
        File  ///< A button that opens a file dialog. The value is the path in UTF-8.
    };

    std::string id;                  ///< Stable identifier used in presets. Never change it after a release.
    std::string name;                ///< Label shown to the user.
    Kind kind = Kind::Text;          ///< The control in the editor.
    std::string fileExtensions = {}; ///< Only for Kind::File, separated by spaces, for example "wav".

    /** Id of a parameter of the same module that decides whether the property is heard, for example a switch between built-in
        and own files. After the user has entered a value, the editor sets this parameter to `activationValue`, so that
        the choice is heard at once. Empty if there is no such parameter. */
    std::string activatedBy = {};
    float activationValue = 1; ///< In the unit of the parameter. For a choice this is the index.
};

/** Everything a module needs to be restored. The preset code turns it into JSON, modules never see JSON. */
struct ModuleState
{
    std::map<std::string, double> parameters;      ///< Values by parameter id, in the unit of the parameter.
    std::map<std::string, std::string> properties; ///< Values by property id.
};

/**
    Services the engine offers to its modules. They outlive every module.

    A service that a later module needs becomes another member here. Existing modules do not notice, because all of them
    receive the whole context.
*/
struct ModuleContext
{
    IRLoader& irLoader; ///< Loads impulse responses in the background.
};

/**
    The one interface behind every effect, amplifier, cabinet and utility.

    Engine, presets, host parameters and editor know a module only through this class and its ModuleInfo. Derive from
    ModuleBase, which implements the bookkeeping. CONTRIBUTING.md shows a complete example.

    @par Life of a module
    The ModuleRegistry creates it on the main thread, loadState() sets its parameters, prepare() announces the sample
    rate, and then the audio thread calls listen() and process() for every block. prepare() can come again with another
    sample rate. The module is destroyed on the main thread, after the audio thread has stopped using it.

    @par Threads
    - prepare() runs while no audio is processed. It may allocate and read files.
    - listen(), process() and reset() run on the audio thread. They must not allocate, lock, wait, touch files or throw.
    - Everything else runs on the main thread, also while process() is running. Values reach the audio thread through
      atomics or a RealtimeSlot, never through shared plain data.
*/
class IAudioModule
{
public:
    virtual ~IAudioModule() = default;

    /** The description of this type of module.
        @return The same facts that the registry has. Valid as long as the module. */
    [[nodiscard]] virtual const ModuleInfo& info() const noexcept = 0;

    /** Gets the module ready to play. Also resets it.
        @param sampleRate   Of all following blocks, in hertz.
        @param maxBlockSize The largest number of frames that listen() and process() will ever receive.
        @par Thread
        Main thread, while no audio is processed. The place for all allocations. */
    virtual void prepare(double sampleRate, int maxBlockSize) = 0;

    /** Receives the clean guitar as the audio interface delivers it, in front of the input level. For modules that react to
        the playing, such as a gate. Comes before every process(), also while the module is bypassed. The guitar is not
        delayed to match the signal in process(), so it is early by the latency of the modules in front.
        @param guitar As many frames as the following process(). Read only.
        @par Thread
        Audio thread. */
    virtual void listen(const AudioBuffer& guitar) noexcept { (void)guitar; }

    /** Replaces the content of the buffer with the processed signal.
        @param buffer Always stereo. May be shorter than announced in prepare(), but never longer.
        @par Thread
        Audio thread. */
    virtual void process(AudioBuffer& buffer) noexcept = 0;

    /** Forgets all past audio, such as filter states and delay lines. Parameters and properties stay.
        @par Thread
        Audio thread, or main thread while no audio is processed. */
    virtual void reset() noexcept = 0;

    /** Delay of the main signal. The graph delays parallel paths by this amount to keep them in phase, so it must not
        change between two calls of prepare().
        @return Samples at the rate of prepare(). */
    [[nodiscard]] virtual int latencySamples() const noexcept { return 0; }

    /** The controls of the module. Host, editor and presets are built from them.
        @return The set must keep its size and order from the constructor on. The values can change at any time. */
    [[nodiscard]] virtual ParameterSet& parameters() noexcept = 0;
    /** The controls of the module for reading.
        @return The same set as the other overload. */
    [[nodiscard]] virtual const ParameterSet& parameters() const noexcept = 0;

    /** Describes the settings that are not numbers.
        @return Must not change during the life of the module. Empty by default. */
    [[nodiscard]] virtual std::vector<PropertyInfo> properties() const { return {}; }

    /** The current value of a property.
        @param id One of properties().
        @return An empty string if the property has no value or does not exist. */
    [[nodiscard]] virtual std::string property(std::string_view id) const
    {
        (void)id;
        return {};
    }

    /** Changes a property. Slow work such as reading a file belongs into the background. Its result appears in status().
        @param id    One of properties().
        @param value The new value. An empty one means that there is none.
        @return A failure if the property does not exist or the value is useless. The sound then stays as it was. */
    virtual Status setProperty(std::string_view id, const std::string& value);

    /** One line for the user about the present state, such as a file that is loading or could not be read. The editor asks
        again with every redraw, so keep it cheap.
        @return Empty if there is nothing to tell. */
    [[nodiscard]] virtual std::string status() const { return {}; }

    /** Collects the values of all parameters and properties. Only override it for state that is neither.
        @return What loadState() needs to restore the module. */
    [[nodiscard]] virtual ModuleState saveState() const;

    /** Restores a state, also one from an older or newer version: missing parameters and properties return to their
        defaults, unknown ones are ignored.
        @param state From saveState() or a preset.
        @return A failure if a property has a problem, such as a missing file. The module stays usable. */
    virtual Status loadState(const ModuleState& state);

    /** Called regularly on the main thread, for example to free memory that the audio thread has handed back. */
    virtual void housekeeping() {}
};

/**
    Implements the bookkeeping, so that a module only has to add its parameters and its sound.

    A module that derives from it offers `static const ModuleInfo& moduleInfo()` and a constructor that takes a
    `const ModuleContext&`. Then ModuleRegistry::add() needs nothing but the class.
*/
class ModuleBase : public IAudioModule
{
public:
    /** Creates a module without parameters.
        @param moduleInfo Is copied. */
    explicit ModuleBase(const ModuleInfo& moduleInfo) : description(moduleInfo) {}
    ModuleBase(const ModuleBase&) = delete;
    ModuleBase& operator=(const ModuleBase&) = delete;

    [[nodiscard]] const ModuleInfo& info() const noexcept override { return description; }
    [[nodiscard]] ParameterSet& parameters() noexcept override { return parameterSet; }
    [[nodiscard]] const ParameterSet& parameters() const noexcept override { return parameterSet; }

protected:
    /** Adds a parameter. Call it only in the constructor, usually to initialise a ParameterRef. The order of the calls is
        the order in the editor and in the host.
        @param parameterInfo Its id must be unique within the module.
        @return Stays valid as long as the module. */
    const Parameter& add(ParameterInfo parameterInfo) { return parameterSet.add(std::move(parameterInfo)); }

private:
    const ModuleInfo description;
    ParameterSet parameterSet;
};

} // namespace gtr

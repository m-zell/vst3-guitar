#pragma once

#include "IControl.h"
#include "gtr/Engine.h"

#include <functional>
#include <string>

/**
    What the controls of the editor may ask of the plugin.

    Controls never keep pointers into the engine, because a change of the routing replaces its modules. They copy what
    they show and use addresses such as "preamp_a/treble" for the rest.
*/
class EditorHost
{
public:
    virtual ~EditorHost() = default;

    /** The module types that the user can choose from.
        @return Filled with all modules. */
    [[nodiscard]] virtual const gtr::ModuleRegistry& modules() const = 0;
    /** The value of a parameter.
        @param address ParameterEntry::address, for example "preamp_a/treble".
        @return In the unit of the parameter, 0 if there is no such parameter. */
    [[nodiscard]] virtual double valueOf(const std::string& address) const = 0;
    /** Like a click on a switch: the host records it as automation.
        @param address ParameterEntry::address of a switch. */
    virtual void toggle(const std::string& address) = 0;

    /** Whether the main output exceeded 0 dB since the warning was reset.
        @return True as long as the warning should be visible. */
    [[nodiscard]] virtual bool outputHasClipped() const = 0;

    /** The module whose controls are shown.
        @return GraphNode::id, Engine::kTunerId or Engine::kOutputId. */
    [[nodiscard]] virtual const std::string& selected() const = 0;
    /** Shows the controls of another module.
        @param nodeId GraphNode::id, Engine::kTunerId or Engine::kOutputId. */
    virtual void select(const std::string& nodeId) = 0;

    /** Applies a change to the routing that can be undone. A change that breaks a rule of gtr::placement does nothing, so
        show beforehand that it is not possible.
        @param change Changes the graph and returns the id of the module to select, or an empty string if nothing should
            change. */
    virtual void changeRouting(const std::function<std::string(gtr::AudioGraph&)>& change) = 0;

    /** Opens a text field.
        @param area Where it appears.
        @param text What it contains at first.
        @param done Receives the new text, unless the user cancels. */
    virtual void askForText(const iplug::igraphics::IRECT& area, const std::string& text,
                            std::function<void(const std::string&)> done) = 0;
};

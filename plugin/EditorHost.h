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

    [[nodiscard]] virtual const gtr::ModuleRegistry& modules() const = 0;
    /** The value of a parameter in its own unit, 0 if there is no such parameter. */
    [[nodiscard]] virtual double valueOf(const std::string& address) const = 0;
    /** Like a click on a switch: the host records it as automation. */
    virtual void toggle(const std::string& address) = 0;

    /** Whether the main output exceeded 0 dB since the warning was reset. */
    [[nodiscard]] virtual bool outputHasClipped() const = 0;

    [[nodiscard]] virtual const std::string& selected() const = 0;
    virtual void select(const std::string& nodeId) = 0;

    /** Applies a change to the routing that can be undone. The function changes the graph and returns the id of the
        module to select, or an empty string if nothing should change. A change that breaks a rule of gtr::placement is
        refused, and the reason appears in the status line. */
    virtual void changeRouting(const std::function<std::string(gtr::AudioGraph&)>& change) = 0;

    /** Shows a message in the status line. */
    virtual void tell(const std::string& text) = 0;

    /** Opens a text field over the area. `done` receives the text, unless the user cancels. */
    virtual void askForText(const iplug::igraphics::IRECT& area, const std::string& text,
                            std::function<void(const std::string&)> done) = 0;
};

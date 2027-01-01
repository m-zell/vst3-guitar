#pragma once

#include "EditorHost.h"
#include "gtr/dsp/Tuner.h"

#include <array>
#include <functional>
#include <string>

/** Shortens a text with "..." until it fits. */
std::string fitText(iplug::igraphics::IGraphics& graphics, const iplug::igraphics::IText& font, const std::string& text,
                    float width);

/** The name of the plugin as a drawing. */
class Logo final : public iplug::igraphics::IControl
{
public:
    explicit Logo(const iplug::igraphics::IRECT& bounds) : IControl(bounds) { mIgnoreMouse = true; }

    void Draw(iplug::igraphics::IGraphics& graphics) override;
};

/** The background of the selected module, with a mark in the colour of its category. */
class ModulePanel final : public iplug::igraphics::IControl
{
public:
    ModulePanel(const iplug::igraphics::IRECT& bounds, float heightOfHeader, const iplug::igraphics::IColor& markColor)
        : IControl(bounds), headerHeight(heightOfHeader), color(markColor)
    {
        mIgnoreMouse = true;
    }

    void Draw(iplug::igraphics::IGraphics& graphics) override;

private:
    const float headerHeight;
    const iplug::igraphics::IColor color;
};

/** A button that calls a function when it is released. */
class TextButton final : public iplug::igraphics::IControl
{
public:
    /** A lamp shows whether the button is lit. The label then moves to the left and the caption stands on the right in a
        quieter colour. */
    TextButton(const iplug::igraphics::IRECT& bounds, std::string label, std::function<void()> action, bool lit = false,
               bool enabled = true, std::string caption = {}, bool hasLamp = false);

    void Draw(iplug::igraphics::IGraphics& graphics) override;
    void OnMouseDown(float x, float y, const iplug::igraphics::IMouseMod& mod) override;
    void OnMouseUp(float x, float y, const iplug::igraphics::IMouseMod& mod) override;

private:
    const std::string label, caption;
    const std::function<void()> action;
    const bool lit, enabled, withLamp;
    bool pressed = false;
};

/** What a control needs to know about its parameter. */
struct ParameterBinding
{
    gtr::ParameterInfo info;
    int slot = -1;         ///< Host parameter. Without one `set` receives the changes.
    double normalized = 0; ///< Current value.
    double defaultNormalized = 0;
    std::function<void(double normalized)> set;
};

/** Shared by the three controls below. A binding with a slot is connected to the host parameter, so that iPlug2 handles
    automation. The other ones only exist when all slots are in use. */
class ParameterControl : public iplug::igraphics::IKnobControlBase
{
public:
    ParameterControl(const iplug::igraphics::IRECT& bounds, ParameterBinding parameter);

    void OnMouseDblClick(float x, float y, const iplug::igraphics::IMouseMod& mod) override;
    void OnMouseOver(float x, float y, const iplug::igraphics::IMouseMod& mod) override;

protected:
    void drawLabel(iplug::igraphics::IGraphics& graphics);
    /** In the unit of the parameter. */
    [[nodiscard]] double plainValue() const { return binding.info.fromNormalized(GetValue()); }

    const ParameterBinding binding;
};

/** Drag to turn, with Shift or Ctrl for small steps. A double click resets, a click on the number edits it. */
class Knob final : public ParameterControl
{
public:
    Knob(const iplug::igraphics::IRECT& bounds, ParameterBinding parameter, EditorHost& editorHost);

    void Draw(iplug::igraphics::IGraphics& graphics) override;
    void OnMouseDown(float x, float y, const iplug::igraphics::IMouseMod& mod) override;
    void OnMouseDrag(float x, float y, float dX, float dY, const iplug::igraphics::IMouseMod& mod) override;

private:
    [[nodiscard]] iplug::igraphics::IRECT valueArea() const { return mRECT.GetFromBottom(22); }

    EditorHost& host;
};

/** An on/off switch. */
class Switch final : public ParameterControl
{
public:
    using ParameterControl::ParameterControl;

    void Draw(iplug::igraphics::IGraphics& graphics) override;
    void OnMouseDown(float x, float y, const iplug::igraphics::IMouseMod& mod) override;
    void OnMouseUp(float, float, const iplug::igraphics::IMouseMod&) override {}
    void OnMouseDrag(float, float, float, float, const iplug::igraphics::IMouseMod&) override {}
    void OnMouseWheel(float, float, const iplug::igraphics::IMouseMod&, float) override {}
    void OnMouseDblClick(float x, float y, const iplug::igraphics::IMouseMod& mod) override { OnMouseDown(x, y, mod); }
};

/** All choices below each other. Lists that are too long for this scroll with the mouse wheel. */
class ChoiceList final : public ParameterControl
{
public:
    using ParameterControl::ParameterControl;

    void Draw(iplug::igraphics::IGraphics& graphics) override;
    void OnMouseDown(float x, float y, const iplug::igraphics::IMouseMod& mod) override;
    void OnMouseUp(float, float, const iplug::igraphics::IMouseMod&) override {}
    void OnMouseDrag(float, float, float, float, const iplug::igraphics::IMouseMod&) override {}
    void OnMouseWheel(float x, float y, const iplug::igraphics::IMouseMod& mod, float d) override;
    void OnMouseDblClick(float x, float y, const iplug::igraphics::IMouseMod& mod) override { OnMouseDown(x, y, mod); }

private:
    static constexpr int kVisible = 4;
    [[nodiscard]] int count() const { return int(binding.info.choices.size()); }
    [[nodiscard]] int firstVisible() const;
    [[nodiscard]] iplug::igraphics::IRECT rowArea(int row) const;
};

/** Note name and a scale from -50 to 50 cents. */
class TunerDisplay final : public iplug::igraphics::IControl
{
public:
    explicit TunerDisplay(const iplug::igraphics::IRECT& bounds) : IControl(bounds) { mIgnoreMouse = true; }

    void show(bool isOn, const gtr::Tuner::Reading& newReading);
    void Draw(iplug::igraphics::IGraphics& graphics) override;

private:
    bool on = false;
    gtr::Tuner::Reading reading;
};

/** What the meter of the main output shows. Survives the window, so that no overload goes unnoticed. */
struct OutputLevels
{
    static constexpr float kFloor = -60;

    std::array<float, 2> decibels{kFloor, kFloor}; ///< Rises at once and falls slowly.
    float highest = kFloor;                        ///< Since the last reset.
    bool clipped = false;                          ///< Exceeded 0 dB since the last reset.

    /** Takes the peaks since the last call, 1 is full scale. */
    void update(const std::array<float, 2>& peaks, double secondsSinceLastCall);
    void reset()
    {
        highest = kFloor;
        clipped = false;
    }
    bool operator==(const OutputLevels&) const = default;
};

/** Two bars, the highest level and a clip warning that stays until a click resets it. */
class LevelMeter final : public iplug::igraphics::IControl
{
public:
    LevelMeter(const iplug::igraphics::IRECT& bounds, const OutputLevels& current, std::function<void()> reset);

    void show(const OutputLevels& newLevels);
    void Draw(iplug::igraphics::IGraphics& graphics) override;
    void OnMouseDown(float x, float y, const iplug::igraphics::IMouseMod& mod) override;

private:
    OutputLevels levels;
    const std::function<void()> onReset;
};

/** Invisible. iPlug2 needs a control that receives the text of a text field. */
class TextReceiver final : public iplug::igraphics::IControl
{
public:
    TextReceiver() : IControl(iplug::igraphics::IRECT())
    {
        mIgnoreMouse = true;
        SetTextEntryLength(40);
    }

    void ask(const iplug::igraphics::IRECT& area, const std::string& text, std::function<void(const std::string&)> callback);
    void Draw(iplug::igraphics::IGraphics&) override {}
    void OnTextEntryCompletion(const char* text, int) override;

private:
    std::function<void(const std::string&)> done;
};

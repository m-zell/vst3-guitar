#include "IPlug_include_in_plug_hdr.h"
#include "IControls.h"

#include "EditorControls.h"
#include "Drawing.h"
#include "Theme.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

using namespace iplug;
using namespace igraphics;

std::string fitText(IGraphics& graphics, const IText& font, const std::string& text, float width)
{
    const auto fits = [&](const std::string& candidate)
    {
        IRECT area;
        return graphics.MeasureText(font, candidate.c_str(), area) <= width;
    };
    if (fits(text))
        return text;
    auto shorter = text;
    while (!shorter.empty())
    {
        // Never cut a character of several bytes in half
        do
            shorter.pop_back();
        while (!shorter.empty() && (shorter.back() & 0x80) != 0 && (shorter.back() & 0x40) == 0);
        if (!shorter.empty() && (shorter.back() & 0xC0) == 0xC0)
            shorter.pop_back();
        if (fits(shorter + "..."))
            break;
    }
    return shorter + "...";
}

// ================= Logo and panel =================

void Logo::Draw(IGraphics& graphics)
{
    constexpr float height = 30;
    const auto top = mRECT.MH() - height * 0.5f;
    const auto right = mRECT.L + 4 + drawing::logoLetters(graphics, mRECT.L + 4, top, height);
    graphics.DrawLine(theme::outline, right + 10, top + 1, right + 10, top + height - 1);
    const auto words = IRECT(right + 21, top, mRECT.R, top + height);
    drawing::spacedText(graphics, theme::strongFont(19, theme::text, EAlign::Near), "AMP SIM", words.GetFromTop(18), 3.2f);
    drawing::spacedText(graphics, theme::font(10.5f, theme::dimmed, EAlign::Near), "ZELL AUDIO TECH", words.GetFromBottom(9),
                        1.5f);
}

void ModulePanel::Draw(IGraphics& graphics)
{
    drawing::dropShadow(graphics, mRECT, 7);
    drawing::fillGradient(graphics, mRECT, 7, theme::panelTop, theme::panelBottom);
    // The lower part is a little darker, divided by an engraved line
    const auto line = mRECT.T + headerHeight;
    graphics.FillRoundRect(IColor(40, 0, 0, 0), IRECT(mRECT.L, line, mRECT.R, mRECT.B), 0, 0, 7, 7);
    graphics.DrawLine(theme::edgeDark, mRECT.L, line, mRECT.R, line);
    graphics.DrawLine(theme::edgeLight, mRECT.L, line + 1, mRECT.R, line + 1);
    graphics.DrawRoundRect(theme::edgeLight, mRECT.GetPadded(-0.5f), 7);
    graphics.FillRoundRect(color, IRECT(mRECT.L, mRECT.T + 13, mRECT.L + 3, line - 13), 0, 2, 2, 0);
}

// ================= TextButton =================

TextButton::TextButton(const IRECT& bounds, std::string buttonLabel, std::function<void()> buttonAction, bool isLit,
                       bool isEnabled, std::string buttonCaption, bool hasLamp)
    : IControl(bounds), label(std::move(buttonLabel)), caption(std::move(buttonCaption)), action(std::move(buttonAction)),
      lit(isLit), enabled(isEnabled), withLamp(hasLamp)
{
    mIgnoreMouse = !enabled;
}

void TextButton::Draw(IGraphics& graphics)
{
    const auto area = mRECT.GetPadded(-0.5f);
    if (enabled && !pressed)
        graphics.FillRoundRect(theme::edgeDark.WithOpacity(0.5f), area.GetVShifted(1.5f), 5);
    if (lit)
        drawing::fillGradient(graphics, area, 5, pressed ? theme::accentDark : theme::litTop, theme::litBottom);
    else if (!enabled || pressed)
        drawing::fillGradient(graphics, area, 5, theme::panelBottom, theme::panelTop);
    else
        drawing::fillGradient(graphics, area, 5, mMouseIsOver ? theme::outline : theme::raisedTop,
                              mMouseIsOver ? theme::raisedHover : theme::raisedBottom);
    graphics.DrawRoundRect(lit ? theme::accent : theme::edgeDark, area, 5);
    if (withLamp)
    {
        drawing::lamp(graphics, area.L + 15, area.MH(), 3.5f, theme::accentLight, lit);
        const auto inside = area.GetPadded(-28, 0, -12, 0);
        const auto labelFont = theme::strongFont(16, theme::text, EAlign::Near);
        IRECT measured;
        const auto labelWidth = graphics.MeasureText(labelFont, label.c_str(), measured);
        graphics.DrawText(labelFont, fitText(graphics, labelFont, label, inside.W()).c_str(), inside);
        const auto captionRoom = inside.W() - labelWidth - 10;
        if (caption.empty() || captionRoom < 30)
            return;
        const auto captionFont = theme::font(13, lit ? theme::text : theme::dimmed, EAlign::Far);
        graphics.DrawText(captionFont, fitText(graphics, captionFont, caption, captionRoom).c_str(), inside);
        return;
    }
    const auto font = theme::font(14, enabled ? theme::text : theme::faint);
    graphics.DrawText(font, fitText(graphics, font, label, area.W() - 8).c_str(), area);
}

void TextButton::OnMouseDown(float, float, const IMouseMod&)
{
    pressed = true;
    SetDirty(false);
}

void TextButton::OnMouseUp(float x, float y, const IMouseMod&)
{
    if (!pressed)
        return;
    pressed = false;
    SetDirty(false);
    if (mRECT.Contains(x, y))
        action();
}

// ================= Parameters =================

ParameterControl::ParameterControl(const IRECT& bounds, ParameterBinding parameter)
    : IKnobControlBase(bounds, parameter.slot >= 0 ? parameter.slot : kNoParameter), binding(std::move(parameter))
{
    SetValue(binding.normalized);
    mHideCursorOnDrag = false;
    if (binding.slot < 0)
        SetActionFunction([set = binding.set](IControl* caller) { set(caller->GetValue()); });
}

void ParameterControl::OnMouseDblClick(float, float, const IMouseMod&)
{
    SetValueFromUserInput(binding.defaultNormalized);
}

void ParameterControl::OnMouseOver(float x, float y, const IMouseMod& mod)
{
    IControl::OnMouseOver(x, y, mod);
}

void ParameterControl::drawLabel(IGraphics& graphics)
{
    const auto font = theme::font(14, theme::dimmed);
    graphics.DrawText(font, fitText(graphics, font, binding.info.name, mRECT.W()).c_str(), mRECT.GetFromTop(18));
}

Knob::Knob(const IRECT& bounds, ParameterBinding parameter, EditorHost& editorHost)
    : ParameterControl(bounds, std::move(parameter)), host(editorHost)
{
}

void Knob::Draw(IGraphics& graphics)
{
    drawLabel(graphics);
    const auto area = mRECT.GetReducedFromTop(20).GetReducedFromBottom(22);
    const auto x = area.MW(), y = area.MH() + 2, radius = std::min(area.W(), area.H()) * 0.5f - 2;
    constexpr float start = -135, end = 135;
    const auto angle = start + (end - start) * float(GetValue());

    // Values around zero, such as pan and decibels, fill from the middle
    const auto& info = binding.info;
    const auto anchor = info.minimum < 0 && info.maximum > 0 ? start + (end - start) * float(info.toNormalized(0)) : start;
    const auto active = mMouseIsOver || mMouseDown;
    for (int mark = 0; mark <= 10; ++mark)
        graphics.DrawRadialLine(theme::faint, x, y, start + (end - start) * 0.1f * float(mark), radius - 1, radius + 2);
    const auto track = radius - 5;
    graphics.DrawArc(theme::fieldTop, x, y, track, start, end, nullptr, 4);
    if (const auto from = std::min(anchor, angle), to = std::max(anchor, angle); to - from > 0.5f)
    {
        graphics.DrawArc(theme::accent.WithOpacity(0.2f), x, y, track, from, to, nullptr, 8);
        graphics.DrawArc(theme::accent, x, y, track, from, to, nullptr, 3);
    }

    // A metal cap with a bright upper edge above its shadow
    const auto cap = radius - 10;
    const auto circle = [&](float size, const IColor& top, const IColor& bottom)
    {
        graphics.PathCircle(x, y, size);
        graphics.PathFill(IPattern::CreateLinearGradient(x, y - size, x, y + size, {{top, 0}, {bottom, 1}}));
    };
    graphics.PathCircle(x, y + 4, cap + 4);
    graphics.PathFill(IPattern::CreateRadialGradient(x, y + 4, cap + 4, {{IColor(200, 0, 0, 0), 0.8f}, {IColor(0, 0, 0, 0), 1}}));
    circle(cap, theme::capEdgeTop, theme::capEdgeBottom);
    circle(cap - 1.5f, active ? theme::raisedTop : theme::raised, theme::panelBottom);
    circle(cap * 0.74f, theme::panelBottom, active ? theme::raisedTop : theme::raised);
    graphics.DrawRadialLine(theme::text, x, y, angle, cap * 0.42f, cap - 3, nullptr, 3);

    const auto number = valueArea();
    if (active)
        graphics.FillRoundRect(theme::raised, number.GetMidHPadded(34).GetPadded(-1), 3);
    graphics.DrawText(theme::strongFont(14), info.format(plainValue()).c_str(), number);
}

void Knob::OnMouseDown(float x, float y, const IMouseMod& mod)
{
    if (!valueArea().Contains(x, y))
        return ParameterControl::OnMouseDown(x, y, mod);
    const auto area = valueArea().GetMidHPadded(34);
    host.askForText(area, binding.info.format(plainValue()),
                    [this](const std::string& text)
                    {
                        char* end = nullptr;
                        const auto value = std::strtod(text.c_str(), &end);
                        if (end == text.c_str())
                            return;
                        if (binding.slot >= 0)
                            GetDelegate()->BeginInformHostOfParamChangeFromUI(binding.slot);
                        SetValueFromUserInput(binding.info.toNormalized(value));
                        if (binding.slot >= 0)
                            GetDelegate()->EndInformHostOfParamChangeFromUI(binding.slot);
                    });
}

void Knob::OnMouseDrag(float x, float y, float dX, float dY, const IMouseMod& mod)
{
    if (mMouseDown)
        ParameterControl::OnMouseDrag(x, y, dX, dY, mod);
}

void Switch::Draw(IGraphics& graphics)
{
    drawLabel(graphics);
    const auto on = GetValue() >= 0.5;
    const auto body = mRECT.GetReducedFromTop(20).GetReducedFromBottom(22).GetCentredInside(46, 24);
    drawing::recessedField(graphics, body, 12);
    if (on)
    {
        drawing::glowAround(graphics, body, 12, theme::accent);
        drawing::fillGradient(graphics, body.GetPadded(-1), 11, theme::accentDeep, theme::accent);
    }
    const auto handle = (on ? body.GetFromRight(body.H()) : body.GetFromLeft(body.H())).GetPadded(-3);
    drawing::dropShadow(graphics, handle.GetPadded(-2), 7);
    drawing::fillGradient(graphics, handle, 9, on || mMouseIsOver ? theme::metalLight : theme::metalDark,
                          on || mMouseIsOver ? theme::metalDark : theme::faint);
    graphics.DrawText(theme::font(14, on ? theme::text : theme::dimmed), on ? "On" : "Off", mRECT.GetFromBottom(22));
}

void Switch::OnMouseDown(float, float, const IMouseMod&)
{
    SetValueFromUserInput(GetValue() >= 0.5 ? 0 : 1);
}

int ChoiceList::firstVisible() const
{
    return std::clamp(int(plainValue()) - kVisible / 2, 0, std::max(0, count() - kVisible));
}

IRECT ChoiceList::rowArea(int row) const
{
    constexpr float height = 22;
    const auto rows = std::min(count(), kVisible);
    const auto list = mRECT.GetReducedFromTop(22).GetPadded(-3, 0, -3, 0).GetFromTop(height * float(rows));
    return list.GetFromTop(height).GetVShifted(height * float(row));
}

void ChoiceList::Draw(IGraphics& graphics)
{
    drawLabel(graphics);
    const auto rows = std::min(count(), kVisible);
    const auto all = rowArea(0).Union(rowArea(rows - 1));
    drawing::recessedField(graphics, all.GetPadded(2), 5);
    for (int row = 0; row < rows; ++row)
    {
        const auto index = firstVisible() + row;
        const auto chosen = index == int(plainValue());
        const auto area = rowArea(row);
        if (chosen)
        {
            drawing::fillGradient(graphics, area, 4, theme::litTop, theme::litBottom);
            graphics.DrawRoundRect(theme::accent, area.GetPadded(-0.5f), 4);
        }
        const auto font = theme::font(14, chosen ? theme::text : theme::dimmed);
        graphics.DrawText(font, fitText(graphics, font, binding.info.choices[size_t(index)], area.W() - 6).c_str(), area);
    }
}

void ChoiceList::OnMouseDown(float x, float y, const IMouseMod&)
{
    const auto first = firstVisible(); // moves with the value
    for (int row = 0; row < std::min(count(), kVisible); ++row)
        if (rowArea(row).Contains(x, y))
            return SetValueFromUserInput(binding.info.toNormalized(first + row));
}

void ChoiceList::OnMouseWheel(float, float, const IMouseMod&, float d)
{
    if (d != 0 && count() > kVisible)
        SetValueFromUserInput(binding.info.toNormalized(plainValue() + (d > 0 ? -1 : 1)));
}

// ================= TunerDisplay =================

void TunerDisplay::show(bool isOn, const gtr::Tuner::Reading& newReading)
{
    const auto same = on == isOn && reading.midiNote == newReading.midiNote && reading.valid() == newReading.valid() &&
                      std::abs(reading.cents - newReading.cents) < 0.2f;
    if (same)
        return;
    on = isOn;
    reading = newReading;
    SetDirty(false);
}

void TunerDisplay::Draw(IGraphics& graphics)
{
    drawing::recessedField(graphics, mRECT.GetPadded(-0.5f), 5);
    const auto valid = on && reading.valid();
    const auto inTune = valid && std::abs(reading.cents) < 3;
    const auto size = std::min(mRECT.H() * 0.62f, 44.0f);
    const auto name = mRECT.GetFromLeft(size * 2.6f);
    graphics.DrawText(theme::font(on ? size : size * 0.75f, inTune  ? theme::good
                                                            : valid ? theme::text
                                                                    : theme::faint),
                      on ? reading.noteName().c_str() : "Tuner", name);

    const auto scale = mRECT.GetReducedFromLeft(name.W()).GetPadded(-10, 0, -size * 2.4f, 0);
    const auto x = [&](float cents) { return scale.MW() + scale.W() * 0.01f * cents; };
    for (int cents = -50; cents <= 50; cents += 10)
    {
        const auto height = mRECT.H() * (cents == 0 ? 0.3f : 0.14f);
        graphics.DrawLine(cents == 0 ? theme::dimmed : theme::outline, x(float(cents)), scale.MH() - height, x(float(cents)),
                          scale.MH() + height, nullptr, 1);
    }
    if (!valid)
        return;
    const auto height = mRECT.H() * 0.34f;
    graphics.FillRoundRect(inTune ? theme::good : theme::accent,
                           IRECT(x(reading.cents) - 2, scale.MH() - height, x(reading.cents) + 2, scale.MH() + height), 2);
    char text[24];
    std::snprintf(text, sizeof text, "%+.0f ct", double(reading.cents) + 0.0);
    graphics.DrawText(theme::font(13, theme::dimmed), text, mRECT.GetFromRight(size * 2.4f));
}

// ================= LevelMeter =================

void OutputLevels::update(const std::array<float, 2>& peaks, double secondsSinceLastCall)
{
    constexpr double fallPerSecond = 24;
    for (size_t channel = 0; channel < peaks.size(); ++channel)
    {
        const auto level = peaks[channel] > 0 ? std::max(kFloor, 20 * std::log10(peaks[channel])) : kFloor;
        const auto fallen = decibels[channel] - float(fallPerSecond * std::clamp(secondsSinceLastCall, 0.0, 10.0));
        decibels[channel] = std::max(level, fallen);
        highest = std::max(highest, level);
        clipped = clipped || peaks[channel] > 1.0f;
    }
}

LevelMeter::LevelMeter(const IRECT& bounds, const OutputLevels& current, std::function<void()> reset)
    : IControl(bounds), levels(current), onReset(std::move(reset))
{
    SetTooltip("Click to reset the highest level and the clip warning");
}

void LevelMeter::show(const OutputLevels& newLevels)
{
    if (levels == newLevels)
        return;
    levels = newLevels;
    SetDirty(false);
}

void LevelMeter::OnMouseDown(float, float, const IMouseMod&)
{
    onReset();
}

void LevelMeter::Draw(IGraphics& graphics)
{
    constexpr float top = 6, warning = -6, barHeight = 12;
    drawing::recessedField(graphics, mRECT.GetPadded(-0.5f), 5);
    const auto inside = mRECT.GetPadded(-14, -10, -14, -8);

    const auto header = inside.GetFromTop(22);
    char text[40] = "Highest level  -";
    if (levels.highest > OutputLevels::kFloor)
        std::snprintf(text, sizeof text, "Highest level  %.1f dB", double(levels.highest) + 0.0);
    graphics.DrawText(theme::font(14, theme::dimmed, EAlign::Near), text, header);
    const auto lamp = header.GetFromRight(54);
    graphics.FillRoundRect(levels.clipped ? theme::clip : theme::raised, lamp, 4);
    graphics.DrawText(theme::font(13, levels.clipped ? theme::text : theme::faint), "CLIP", lamp);

    const auto bars = inside.GetReducedFromTop(32).GetReducedFromLeft(16);
    const auto x = [&](float decibels)
    {
        return bars.L +
               bars.W() * (std::clamp(decibels, OutputLevels::kFloor, top) - OutputLevels::kFloor) / (top - OutputLevels::kFloor);
    };
    for (int channel = 0; channel < 2; ++channel)
    {
        const auto y = bars.T + float(channel) * (barHeight + 4);
        graphics.DrawText(theme::font(12, theme::dimmed), channel == 0 ? "L" : "R",
                          IRECT(inside.L, y, inside.L + 10, y + barHeight));
        graphics.FillRect(theme::raised, IRECT(bars.L, y, bars.R, y + barHeight));
        const auto level = levels.decibels[size_t(channel)];
        const auto part = [&](const IColor& color, float from, float to)
        {
            if (level > from)
                graphics.FillRect(color, IRECT(x(from), y, x(std::min(level, to)), y + barHeight));
        };
        part(theme::good, OutputLevels::kFloor, warning);
        part(theme::accent, warning, 0);
        part(theme::clip, 0, top);
    }
    const auto scaleTop = bars.T + 2 * barHeight + 7;
    for (const auto mark : {-60, -48, -36, -24, -12, -6, 0, 6})
    {
        const auto position = x(float(mark));
        graphics.DrawLine(mark == 0 ? theme::dimmed : theme::outline, position, scaleTop, position, scaleTop + 5, nullptr, 1);
        graphics.DrawText(theme::font(12, mark == 0 ? theme::text : theme::dimmed), std::to_string(mark).c_str(),
                          IRECT(position - 14, scaleTop + 6, position + 14, scaleTop + 20));
    }
}

// ================= TextReceiver =================

void TextReceiver::ask(const IRECT& area, const std::string& text, std::function<void(const std::string&)> callback)
{
    done = std::move(callback);
    GetUI()->CreateTextEntry(*this, theme::font(14), area, text.c_str());
}

void TextReceiver::OnTextEntryCompletion(const char* text, int)
{
    if (const auto callback = std::exchange(done, nullptr))
        callback(text);
}

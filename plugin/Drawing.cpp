#include "IPlug_include_in_plug_hdr.h"
#include "IControls.h"

#include "Drawing.h"

#include <initializer_list>

using namespace iplug;
using namespace igraphics;

namespace drawing
{

void fillGradient(IGraphics& graphics, const IRECT& area, float radius, const IColor& top, const IColor& bottom)
{
    graphics.PathRoundRect(area, radius);
    graphics.PathFill(IPattern::CreateLinearGradient(area, EDirection::Vertical, {{top, 0}, {bottom, 1}}));
}

void dropShadow(IGraphics& graphics, const IRECT& area, float radius)
{
    // Not every drawing backend can blur, a few transparent layers look the same at this size
    for (const auto size : {5.0f, 3.5f, 2.0f, 1.0f})
        graphics.FillRoundRect(IColor(34, 0, 0, 0), area.GetPadded(size).GetVShifted(2), radius + size);
}

void recessedField(IGraphics& graphics, const IRECT& area, float radius)
{
    graphics.FillRoundRect(theme::edgeLight, area.GetVShifted(1), radius);
    fillGradient(graphics, area, radius, theme::fieldTop, theme::fieldBottom);
    graphics.DrawRoundRect(theme::edgeDark, area.GetPadded(-0.5f), radius);
}

void glowAround(IGraphics& graphics, const IRECT& area, float radius, const IColor& color)
{
    for (const auto size : {5.0f, 3.5f, 2.0f})
        graphics.DrawRoundRect(color.WithOpacity(0.14f), area.GetPadded(size * 0.5f), radius + size * 0.5f, nullptr, size);
}

void lamp(IGraphics& graphics, float x, float y, float radius, const IColor& color, bool lit, bool highlighted)
{
    if (!lit)
    {
        graphics.FillCircle(theme::fieldTop, x, y, radius);
        graphics.DrawCircle(highlighted ? color : theme::faint, x, y, radius);
        return;
    }
    const auto reach = radius * 2.6f;
    graphics.PathCircle(x, y, reach);
    graphics.PathFill(IPattern::CreateRadialGradient(x, y, reach, {{color.WithOpacity(0.55f), 0}, {color.WithOpacity(0), 1}}));
    graphics.FillCircle(color, x, y, radius);
    graphics.FillCircle(IColor(150, 255, 244, 224), x, y - radius * 0.2f, radius * 0.45f);
}

float spacedText(IGraphics& graphics, const IText& font, const char* text, const IRECT& area, float spacing)
{
    auto x = area.L;
    for (; *text != 0; ++text)
    {
        if (*text == ' ')
        {
            x += font.mSize * 0.28f + spacing;
            continue;
        }
        const char letter[] = {*text, 0};
        IRECT measured;
        const auto width = graphics.MeasureText(font, letter, measured);
        graphics.DrawText(font, letter, IRECT(x, area.T, x + width, area.B));
        x += width + spacing;
    }
    return x - spacing - area.L;
}

float logoLetters(IGraphics& graphics, float left, float top, float height)
{
    struct Corner
    {
        float x, y; // in units of the height, from the top left
    };
    constexpr float bar = 0.235f, slant = 0.14f;
    auto origin = 0.0f;
    const auto placed = [&](const Corner& corner)
    { return Corner{left + (origin + corner.x + slant * (1 - corner.y)) * height, top + corner.y * height}; };
    const auto letter = [&](std::initializer_list<Corner> corners, const IColor& upper, const IColor& lower)
    {
        for (const auto isShadow : {true, false})
        {
            auto isFirst = true;
            for (const auto& corner : corners)
            {
                const auto [x, y] = placed(corner);
                const auto drop = isShadow ? 1.5f : 0.0f;
                if (std::exchange(isFirst, false))
                    graphics.PathMoveTo(x, y + drop);
                else
                    graphics.PathLineTo(x, y + drop);
            }
            graphics.PathClose();
            graphics.PathFill(isShadow ? IPattern(IColor(150, 0, 0, 0))
                                       : IPattern::CreateLinearGradient(left, top, left, top + height, {{upper, 0}, {lower, 1}}));
        }
    };

    letter({{0, 0},
            {0.92f, 0},
            {0.92f, bar},
            {0.37f, 1 - bar},
            {0.90f, 1 - bar},
            {0.90f, 1},
            {0, 1},
            {0, 1 - bar},
            {0.55f, bar},
            {0, bar}},
           theme::metalLight, theme::metalDark);
    origin = 0.97f;
    letter({{0, 1}, {0.39f, 0}, {0.69f, 0}, {1.08f, 1}, {0.80f, 1}, {0.54f, 0.31f}, {0.28f, 1}}, theme::accentLight,
           theme::accentDeep);
    // A lamp takes the place of the bar in the A
    const auto lampCentre = placed({0.54f, 0.85f});
    lamp(graphics, lampCentre.x, lampCentre.y, height * 0.095f, theme::accentLight, true);
    origin = 1.90f;
    constexpr float width = 0.90f, stem = width * 0.5f;
    letter({{0, 0},
            {width, 0},
            {width, bar},
            {stem + bar * 0.55f, bar},
            {stem + bar * 0.55f, 1},
            {stem - bar * 0.55f, 1},
            {stem - bar * 0.55f, bar},
            {0, bar}},
           theme::metalLight, theme::metalDark);
    return (origin + width + slant) * height;
}

} // namespace drawing

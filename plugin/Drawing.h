#pragma once

#include "Theme.h"

/** Shapes that give the editor its depth: soft shadows, gradients, recessed fields and glowing lamps. */
namespace drawing
{

using iplug::igraphics::IColor;
using iplug::igraphics::IGraphics;
using iplug::igraphics::IRECT;
using iplug::igraphics::IText;

/** A rounded area that changes from one colour at the top to another at the bottom. */
void fillGradient(IGraphics& graphics, const IRECT& area, float radius, const IColor& top, const IColor& bottom);

/** The shadow below a raised rounded area. Draw it before the area. */
void dropShadow(IGraphics& graphics, const IRECT& area, float radius);

/** A dark field that lies deeper than its surroundings, for displays and lists. */
void recessedField(IGraphics& graphics, const IRECT& area, float radius);

/** A light around a rounded area. */
void glowAround(IGraphics& graphics, const IRECT& area, float radius, const IColor& color);

/** A small round lamp, with a glow when it is lit. */
void lamp(IGraphics& graphics, float x, float y, float radius, const IColor& color, bool lit, bool highlighted = false);

/** Draws text with additional space between the letters, from the left and vertically centred. Returns its width.
    Only for ASCII. */
float spacedText(IGraphics& graphics, const IText& font, const char* text, const IRECT& area, float spacing);

/** The letters "ZAT". Returns their width. */
float logoLetters(IGraphics& graphics, float left, float top, float height);

} // namespace drawing

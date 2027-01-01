#pragma once

#include "IGraphicsStructs.h"
#include "config.h"
#include "gtr/core/IAudioModule.h"

/** Colours and fonts of the editor. */
namespace theme
{

using iplug::igraphics::EAlign;
using iplug::igraphics::IColor;
using iplug::igraphics::IText;

inline const IColor window(255, 23, 24, 27), canvas(255, 17, 18, 20), panel(255, 33, 35, 40), raised(255, 47, 50, 57),
    raisedHover(255, 61, 65, 74), outline(255, 70, 74, 84), grid(255, 28, 30, 34);
inline const IColor text(255, 232, 231, 226), dimmed(255, 152, 154, 158), faint(255, 100, 103, 110),
    menuTitle(255, 136, 139, 146);
inline const IColor accent(255, 236, 151, 66), accentDark(255, 110, 72, 36), wire(255, 196, 190, 178),
    wireSilent(255, 74, 77, 84), good(255, 116, 200, 130), clip(255, 226, 74, 62);
/** Ends of the gradients, from the top to the bottom. */
inline const IColor windowTop(255, 38, 40, 45), windowBottom(255, 20, 21, 24), panelTop(255, 42, 44, 50),
    panelBottom(255, 29, 30, 35), raisedTop(255, 62, 65, 74), raisedBottom(255, 43, 45, 52), fieldTop(255, 11, 12, 14),
    fieldBottom(255, 20, 21, 24);
inline const IColor edgeLight(20, 255, 255, 255), edgeDark(255, 8, 9, 10);
inline const IColor accentLight(255, 255, 190, 104), accentDeep(255, 214, 108, 32), metalLight(255, 250, 249, 245),
    metalDark(255, 158, 160, 166), litTop(255, 158, 97, 38), litBottom(255, 100, 62, 28);
inline const IColor capEdgeTop(255, 122, 126, 138), capEdgeBottom(255, 20, 21, 24);
inline const IColor loopFill(26, 236, 151, 66), loopFrame(90, 236, 151, 66);

inline const IColor& categoryColor(gtr::ModuleCategory category)
{
    static const IColor effect(255, 92, 178, 190), amplifier(255, 236, 151, 66), cabinet(255, 190, 132, 214),
        utility(255, 158, 170, 186);
    switch (category)
    {
        case gtr::ModuleCategory::Effect: return effect;
        case gtr::ModuleCategory::Amplifier:
        case gtr::ModuleCategory::Preamp:
        case gtr::ModuleCategory::PowerAmp: return amplifier;
        case gtr::ModuleCategory::Cabinet: return cabinet;
        case gtr::ModuleCategory::Utility: break;
    }
    return utility;
}

inline const char* categoryName(gtr::ModuleCategory category)
{
    switch (category)
    {
        case gtr::ModuleCategory::Effect: return "Effects";
        case gtr::ModuleCategory::Amplifier: return "Amplifiers";
        case gtr::ModuleCategory::Preamp: return "Preamps";
        case gtr::ModuleCategory::PowerAmp: return "Power Amps";
        case gtr::ModuleCategory::Cabinet: return "Cabinets";
        case gtr::ModuleCategory::Utility: break;
    }
    return "Utilities";
}

inline IText font(float size, const IColor& color = text, EAlign align = EAlign::Center)
{
    return {size, color, "Roboto", align, iplug::igraphics::EVAlign::Middle, 0, raised, text};
}

/** For names and titles. */
inline IText strongFont(float size, const IColor& color = text, EAlign align = EAlign::Center)
{
    return {size, color, "Roboto Medium", align, iplug::igraphics::EVAlign::Middle, 0, raised, text};
}

} // namespace theme

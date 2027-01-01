#include "IPlug_include_in_plug_hdr.h"
#include "IControls.h"

#include "Drawing.h"
#include "EditorControls.h"
#include "PresetControls.h"
#include "Theme.h"

#include <algorithm>
#include <cmath>

using namespace iplug;
using namespace igraphics;

namespace
{

constexpr float kTopHeight = 50, kTitleHeight = 28, kBottomHeight = 48, kRowHeight = 30, kPadding = 14, kLeftWidth = 290;

void drawStar(IGraphics& graphics, const IRECT& area, bool isOn, const IColor& color)
{
    for (int corner = 0; corner < 10; ++corner)
    {
        const auto angle = float(corner) * 0.6283185f, radius = corner % 2 == 0 ? 7.5f : 3.2f;
        const auto x = area.MW() + radius * std::sin(angle), y = area.MH() - radius * std::cos(angle);
        if (corner == 0)
            graphics.PathMoveTo(x, y);
        else
            graphics.PathLineTo(x, y);
    }
    graphics.PathClose();
    if (isOn)
        graphics.PathFill(color);
    else
        graphics.PathStroke(color, 1.2f);
}

IRECT starArea(const IRECT& row)
{
    return row.GetFromLeft(32);
}

} // namespace

// ================= PresetDisplay =================

void PresetDisplay::show(const std::string& newName, const std::string& newOrigin, bool isModified, bool isListOpen)
{
    if (name == newName && origin == newOrigin && modified == isModified && listOpen == isListOpen)
        return;
    name = newName;
    origin = newOrigin;
    modified = isModified;
    listOpen = isListOpen;
    SetDirty(false);
}

void PresetDisplay::Draw(IGraphics& graphics)
{
    const auto area = mRECT.GetPadded(-0.5f);
    drawing::recessedField(graphics, area, 5);
    if (mMouseIsOver || listOpen)
        graphics.DrawRoundRect(listOpen ? theme::accent : theme::outline, area, 5);

    // The lamp is lit while the sound is as it was saved, a ring and the word "edited" show a change
    drawing::lamp(graphics, area.L + 14, area.MH(), 3.5f, theme::accentLight, !modified, true);
    const auto inside = nameArea();
    const auto captionFont = theme::font(12, modified ? theme::accent : theme::dimmed, EAlign::Far);
    const auto* caption = modified ? "edited" : origin.c_str();
    IRECT measured;
    const auto captionWidth = graphics.MeasureText(captionFont, caption, measured);
    graphics.DrawText(captionFont, caption, inside);
    const auto font = theme::strongFont(16, theme::text, EAlign::Near);
    graphics.DrawText(font, fitText(graphics, font, name, inside.W() - captionWidth - 10).c_str(), inside);

    const auto x = area.R - 15, y = area.MH(), up = listOpen ? -1.0f : 1.0f;
    for (const auto side : {-1.0f, 1.0f})
        graphics.DrawLine(theme::dimmed, x + side * 4.5f, y - 2 * up, x, y + 2.5f * up, nullptr, 1.6f);
}

// ================= PresetBrowser =================

PresetBrowser::PresetBrowser(const IRECT& window, const IRECT& panelArea, std::vector<Item> builtIn, std::vector<Item> user,
                             PresetBrowserState& browserState, Actions browserActions)
    : IControl(window), panel(panelArea), columns{std::move(builtIn), std::move(user)}, state(browserState),
      actions(std::move(browserActions))
{
    revealCurrent();
    limitScroll();
}

void PresetBrowser::revealCurrent()
{
    for (size_t column = 0; column < columns.size(); ++column)
        for (size_t row = 0; row < columns[column].size(); ++row)
        {
            const auto& item = columns[column][row];
            if (!item.isCurrent || item.sound == state.revealed)
                continue;
            state.revealed = item.sound;
            const auto top = float(row) * kRowHeight, height = columnArea(column).H();
            state.scroll[column] = std::clamp(state.scroll[column], top + kRowHeight - height, std::max(0.0f, top));
        }
}

IRECT PresetBrowser::columnArea(size_t column) const
{
    const auto lists = panel.GetReducedFromTop(kTopHeight + kTitleHeight).GetReducedFromBottom(kBottomHeight);
    return column == 0 ? lists.GetFromLeft(kLeftWidth).GetPadded(-8, 0, -8, 0)
                       : lists.GetReducedFromLeft(kLeftWidth).GetPadded(-8, 0, -8, 0);
}

IRECT PresetBrowser::rowArea(size_t column, size_t row) const
{
    return columnArea(column).GetFromTop(kRowHeight).GetVShifted(float(row) * kRowHeight - state.scroll[column]);
}

IRECT PresetBrowser::closeArea() const
{
    return panel.GetFromTop(kTopHeight).GetFromRight(kPadding + 64).GetPadded(0, 0, -kPadding, 0).GetMidVPadded(13);
}

IRECT PresetBrowser::searchArea() const
{
    return panel.GetFromTop(kTopHeight).GetReducedFromRight(kPadding + 74).GetFromRight(230).GetMidVPadded(13);
}

IRECT PresetBrowser::importArea() const
{
    return panel.GetFromBottom(kBottomHeight).GetReducedFromLeft(kPadding).GetFromLeft(110).GetMidVPadded(13);
}

IRECT PresetBrowser::folderArea() const
{
    return importArea().GetHShifted(116);
}

PresetBrowser::Hit PresetBrowser::hitAt(float x, float y) const
{
    if (!panel.Contains(x, y))
        return {};
    if (closeArea().Contains(x, y))
        return {Part::Close};
    if (const auto search = searchArea(); search.Contains(x, y))
        return {!state.filter.empty() && x > search.R - 26 ? Part::ClearSearch : Part::Search};
    if (importArea().Contains(x, y))
        return {Part::Import};
    if (folderArea().Contains(x, y))
        return {Part::ShowFolder};
    for (size_t column = 0; column < columns.size(); ++column)
    {
        if (!columnArea(column).Contains(x, y))
            continue;
        for (size_t row = 0; row < columns[column].size(); ++row)
        {
            const auto area = rowArea(column, row);
            if (!area.Contains(x, y))
                continue;
            const auto& sound = columns[column][row].sound;
            const auto asksToDelete = sound.kind == gtr::SoundId::Kind::User && sound.name == state.toDelete;
            auto part = Part::Row;
            if (starArea(area).Contains(x, y))
                part = Part::Star;
            else if (column == 1 && lastButton(area).Contains(x, y))
                part = asksToDelete ? Part::KeepPreset : Part::Delete;
            else if (column == 1 && firstButton(area).Contains(x, y))
                part = asksToDelete ? Part::ConfirmDelete : Part::Rename;
            return {part, column, row};
        }
    }
    return {Part::Panel};
}

void PresetBrowser::limitScroll()
{
    for (size_t column = 0; column < columns.size(); ++column)
        state.scroll[column] = std::clamp(state.scroll[column], 0.0f,
                                          std::max(0.0f, float(columns[column].size()) * kRowHeight - columnArea(column).H()));
}

void PresetBrowser::OnMouseDown(float x, float y, const IMouseMod&)
{
    const auto hit = hitAt(x, y);
    const auto isRow = hit.part == Part::Row || hit.part == Part::Star || hit.part == Part::Rename || hit.part == Part::Delete ||
                       hit.part == Part::ConfirmDelete;
    const auto sound = isRow ? columns[hit.column][hit.row].sound : gtr::SoundId();
    state.toDelete.clear();
    SetDirty(false);
    switch (hit.part)
    {
        case Part::Outside:
        case Part::Close: actions.close(); break;
        case Part::Row: actions.choose(sound); break;
        case Part::Star: actions.toggleFavorite(sound); break;
        case Part::Rename: actions.rename(sound.name, rowArea(hit.column, hit.row).GetPadded(-32, -3, -124, -3)); break;
        case Part::Delete: state.toDelete = sound.name; break;
        case Part::ConfirmDelete: actions.remove(sound.name); break;
        case Part::Search: actions.search(searchArea()); break;
        case Part::ClearSearch: actions.clearSearch(); break;
        case Part::Import: actions.importFile(); break;
        case Part::ShowFolder: actions.showFolder(); break;
        case Part::KeepPreset:
        case Part::Panel: break;
    }
}

void PresetBrowser::OnMouseOver(float x, float y, const IMouseMod& mod)
{
    IControl::OnMouseOver(x, y, mod);
    if (const auto hit = hitAt(x, y); hit != hovered)
    {
        hovered = hit;
        SetDirty(false);
    }
}

void PresetBrowser::OnMouseOut()
{
    hovered = {};
    IControl::OnMouseOut();
}

void PresetBrowser::OnMouseWheel(float x, float y, const IMouseMod&, float d)
{
    for (size_t column = 0; column < columns.size(); ++column)
        if (columnArea(column).Contains(x, y))
            state.scroll[column] -= d * kRowHeight;
    limitScroll();
    SetDirty(false);
}

void PresetBrowser::drawButton(IGraphics& graphics, const IRECT& area, const char* label, Part part, bool isWarning)
{
    const auto isHovered = hovered.part == part;
    drawing::fillGradient(graphics, area, 5, isHovered ? theme::outline : theme::raisedTop,
                          isHovered ? theme::raisedHover : theme::raisedBottom);
    graphics.DrawRoundRect(isWarning ? theme::clip : theme::edgeDark, area.GetPadded(-0.5f), 5);
    graphics.DrawText(theme::font(13), label, area);
}

void PresetBrowser::drawRow(IGraphics& graphics, size_t column, size_t row)
{
    const auto area = rowArea(column, row);
    if (!area.Intersects(columnArea(column)))
        return;
    const auto& item = columns[column][row];
    const auto isHovered =
        hovered.column == column && hovered.row == row && hovered.part >= Part::Row && hovered.part <= Part::KeepPreset;
    const auto isUser = item.sound.kind == gtr::SoundId::Kind::User;
    const auto asksToDelete = isUser && item.sound.name == state.toDelete;

    const auto face = area.GetPadded(-1);
    if (item.isCurrent)
    {
        drawing::fillGradient(graphics, face, 4, theme::litTop, theme::litBottom);
        graphics.DrawRoundRect(theme::accent, face.GetPadded(-0.5f), 4);
    }
    else if (isHovered)
        graphics.FillRoundRect(theme::raised, face, 4);

    const auto isLit = item.isFavorite || (isHovered && hovered.part == Part::Star);
    drawStar(graphics, starArea(area), item.isFavorite, item.isCurrent ? theme::text : isLit ? theme::accent : theme::faint);
    auto texts = area.GetPadded(-34, 0, -10, 0);
    if (asksToDelete)
    {
        drawButton(graphics, firstButton(area), "Delete", Part::ConfirmDelete, true);
        drawButton(graphics, lastButton(area), "Keep", Part::KeepPreset);
        texts = texts.GetReducedFromRight(116);
    }
    else if (isUser && isHovered)
    {
        drawButton(graphics, firstButton(area), "Rename", Part::Rename);
        drawButton(graphics, lastButton(area), "Delete", Part::Delete);
        texts = texts.GetReducedFromRight(116);
    }
    if (!item.caption.empty())
    {
        const auto font = theme::font(13, item.isCurrent ? theme::text : theme::dimmed, EAlign::Far);
        IRECT measured;
        const auto width = graphics.MeasureText(font, item.caption.c_str(), measured);
        graphics.DrawText(font, item.caption.c_str(), texts);
        texts = texts.GetReducedFromRight(width + 8);
    }
    const auto font =
        item.isCurrent ? theme::strongFont(15, theme::text, EAlign::Near) : theme::font(15, theme::text, EAlign::Near);
    const auto text = asksToDelete ? "Delete \"" + item.name + "\"?" : item.name;
    graphics.DrawText(font, fitText(graphics, font, text, texts.W()).c_str(), texts);
}

void PresetBrowser::Draw(IGraphics& graphics)
{
    graphics.FillRect(IColor(120, 0, 0, 0), mRECT);
    drawing::dropShadow(graphics, panel, 8);
    drawing::fillGradient(graphics, panel, 8, theme::panelTop, theme::panelBottom);

    const auto top = panel.GetFromTop(kTopHeight);
    graphics.DrawText(theme::strongFont(18, theme::text, EAlign::Near), "Presets", top.GetPadded(-kPadding, 0, 0, 0));
    drawButton(graphics, closeArea(), "Close", Part::Close);
    const auto search = searchArea();
    drawing::recessedField(graphics, search, 5);
    if (hovered.part == Part::Search)
        graphics.DrawRoundRect(theme::outline, search.GetPadded(-0.5f), 5);
    const auto isFiltered = !state.filter.empty();
    const auto searchFont = theme::font(14, isFiltered ? theme::text : theme::menuTitle, EAlign::Near);
    graphics.DrawText(searchFont,
                      isFiltered ? fitText(graphics, searchFont, state.filter, search.W() - 40).c_str()
                                 : "Search, then press Enter",
                      search.GetPadded(-10, 0, -28, 0));
    if (isFiltered)
        for (const auto side : {-1.0f, 1.0f})
            graphics.DrawLine(hovered.part == Part::ClearSearch ? theme::accent : theme::dimmed, search.R - 18,
                              search.MH() - 4 * side, search.R - 10, search.MH() + 4 * side, nullptr, 1.5f);

    for (size_t column = 0; column < columns.size(); ++column)
    {
        const auto area = columnArea(column);
        drawing::recessedField(graphics, area.GetPadded(2), 5);
        const auto title = IRECT(area.L, panel.T + kTopHeight, area.R, area.T - 4).GetHPadded(-4);
        const auto count = std::to_string(columns[column].size());
        graphics.DrawText(theme::font(13, theme::accent, EAlign::Near), column == 0 ? "Built-in" : "My Presets", title);
        graphics.DrawText(theme::font(13, theme::menuTitle, EAlign::Far), count.c_str(), title);

        graphics.PathClipRegion(area);
        for (size_t row = 0; row < columns[column].size(); ++row)
            drawRow(graphics, column, row);
        if (const auto height = float(columns[column].size()) * kRowHeight; height > area.H() + 1)
            graphics.FillRoundRect(
                theme::outline,
                IRECT::MakeXYWH(area.R - 3, area.T + state.scroll[column] / height * area.H(), 4, area.H() / height * area.H()),
                2);
        graphics.PathClipRegion();
        if (columns[column].empty())
            graphics.DrawText(theme::font(14, theme::dimmed),
                              isFiltered ? "Nothing found" : "\"Save As\" puts your own sounds here", area.GetFromTop(80));
    }

    drawButton(graphics, importArea(), "Import File...", Part::Import);
    drawButton(graphics, folderArea(), "Show Folder", Part::ShowFolder);
    graphics.DrawText(theme::font(13, theme::dimmed, EAlign::Far), "The star puts a sound into the row for quick switching",
                      panel.GetFromBottom(kBottomHeight).GetHPadded(-kPadding));
    graphics.DrawRoundRect(theme::outline, panel.GetPadded(-0.5f), 8);
}

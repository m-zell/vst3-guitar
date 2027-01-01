#pragma once

#include "IControl.h"
#include "gtr/state/PresetLibrary.h"

#include <array>
#include <functional>
#include <string>
#include <vector>

/** Shows the name of the current sound, and with a dot that it was changed. A click opens the list. */
class PresetDisplay final : public iplug::igraphics::IControl
{
public:
    PresetDisplay(const iplug::igraphics::IRECT& bounds, std::function<void()> openList)
        : IControl(bounds), onClick(std::move(openList))
    {
    }

    void show(const std::string& newName, const std::string& newOrigin, bool isModified, bool isListOpen);
    /** Where the name can be edited. */
    [[nodiscard]] iplug::igraphics::IRECT nameArea() const { return mRECT.GetPadded(-26, -2, -30, -2); }

    void Draw(iplug::igraphics::IGraphics& graphics) override;
    void OnMouseDown(float, float, const iplug::igraphics::IMouseMod&) override { onClick(); }

private:
    const std::function<void()> onClick;
    std::string name, origin;
    bool modified = false, listOpen = false;
};

/** Survives the window and every change of the layout. */
struct PresetBrowserState
{
    bool isOpen = false;
    std::array<float, 2> scroll{};
    std::string filter;
    gtr::SoundId revealed; ///< The sound to which the list has scrolled.
    std::string toDelete;  ///< The preset for which the list asks whether it should be deleted.
};

/**
    The list of all sounds: the built-in ones on the left, those of the user on the right. It covers everything below
    the preset bar and the favorites, which stay in use. Choosing a sound leaves it open, so that one can listen to several. A
   click outside closes it.
*/
class PresetBrowser final : public iplug::igraphics::IControl
{
public:
    struct Item
    {
        gtr::SoundId sound;
        std::string name, caption;
        bool isFavorite = false, isCurrent = false;
    };

    struct Actions
    {
        std::function<void(const gtr::SoundId&)> choose, toggleFavorite;
        std::function<void(const std::string& name, const iplug::igraphics::IRECT& area)> rename;
        std::function<void(const std::string& name)> remove;
        std::function<void(const iplug::igraphics::IRECT& area)> search;
        std::function<void()> clearSearch, importFile, showFolder, close;
    };

    PresetBrowser(const iplug::igraphics::IRECT& window, const iplug::igraphics::IRECT& panelArea, std::vector<Item> builtIn,
                  std::vector<Item> user, PresetBrowserState& browserState, Actions browserActions);

    void Draw(iplug::igraphics::IGraphics& graphics) override;
    void OnMouseDown(float x, float y, const iplug::igraphics::IMouseMod& mod) override;
    void OnMouseDblClick(float x, float y, const iplug::igraphics::IMouseMod& mod) override { OnMouseDown(x, y, mod); }
    void OnMouseOver(float x, float y, const iplug::igraphics::IMouseMod& mod) override;
    void OnMouseOut() override;
    void OnMouseWheel(float x, float y, const iplug::igraphics::IMouseMod& mod, float d) override;

private:
    enum class Part
    {
        Outside,
        Panel, ///< Nothing to click.
        Row,
        Star,
        Rename,
        Delete,
        ConfirmDelete,
        KeepPreset,
        Search,
        ClearSearch,
        Import,
        ShowFolder,
        Close
    };
    struct Hit
    {
        Part part = Part::Outside;
        size_t column = 0, row = 0;
        bool operator==(const Hit&) const = default;
    };
    using IRECT = iplug::igraphics::IRECT;
    using IGraphics = iplug::igraphics::IGraphics;

    [[nodiscard]] IRECT columnArea(size_t column) const;
    [[nodiscard]] IRECT rowArea(size_t column, size_t row) const;
    /** The right and the left one of the two buttons at the end of a row. */
    [[nodiscard]] static IRECT lastButton(const IRECT& row) { return row.GetFromRight(58).GetPadded(-3); }
    [[nodiscard]] static IRECT firstButton(const IRECT& row) { return lastButton(row).GetHShifted(-60); }
    [[nodiscard]] IRECT searchArea() const;
    [[nodiscard]] IRECT closeArea() const;
    [[nodiscard]] IRECT importArea() const;
    [[nodiscard]] IRECT folderArea() const;
    [[nodiscard]] Hit hitAt(float x, float y) const;
    void limitScroll();
    /** Scrolls to the current sound when another one was chosen. */
    void revealCurrent();

    void drawButton(IGraphics& graphics, const IRECT& area, const char* label, Part part, bool isWarning = false);
    void drawRow(IGraphics& graphics, size_t column, size_t row);

    const IRECT panel;
    std::array<std::vector<Item>, 2> columns;
    PresetBrowserState& state;
    const Actions actions;
    Hit hovered;
};

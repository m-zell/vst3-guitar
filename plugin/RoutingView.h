#pragma once

#include "EditorHost.h"
#include "RoutingLayout.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

/**
    The signal flow as blocks and wires, and everything the mouse can do with it:

    - Click a block to edit it, click its lamp to bypass it (or to mute a path), right-click it for more.
    - Drag a block onto a "+" to move it there. Places that do not suit the module are crossed out meanwhile.
    - Click a "+" to insert a module at this place.
    - Click the fork below a "+" to split the signal there into a parallel path.
    - Drag from the fork, or from the dot at the right side of a block, to a later block to do the same.
    - Drag the background or turn the wheel to scroll.

    It shows a copy of the routing. After a change the editor creates a new view.
*/
class RoutingView final : public iplug::igraphics::IControl
{
public:
    /** Survives the view, so that a change does not scroll back to the start. */
    struct Scroll
    {
        float x = 0, y = 0;
    };

    RoutingView(const iplug::igraphics::IRECT& bounds, EditorHost& editorHost, gtr::AudioGraph currentGraph, Scroll& position);

    /** Looks for changes of the values that the blocks show, for example by automation. */
    void refresh();
    /** While a menu is open the view must not be deleted. */
    [[nodiscard]] bool isMenuOpen() const { return menuOpen; }
    /** Whether any other module suits the place of this one. Not while a menu is open. */
    [[nodiscard]] bool canReplace(const std::string& nodeId);
    /** The menu for the place of the selected module, for buttons outside of the view. */
    void openReplaceMenu(const std::string& nodeId, const iplug::igraphics::IRECT& area);
    /** Asks where a new path that starts in front of a module joins the signal again. */
    void openSplitMenu(const std::string& nodeId, const iplug::igraphics::IRECT& area);

    void Draw(iplug::igraphics::IGraphics& graphics) override;
    void OnMouseDown(float x, float y, const iplug::igraphics::IMouseMod& mod) override;
    void OnMouseDrag(float x, float y, float dX, float dY, const iplug::igraphics::IMouseMod& mod) override;
    void OnMouseUp(float x, float y, const iplug::igraphics::IMouseMod& mod) override;
    void OnMouseDblClick(float x, float y, const iplug::igraphics::IMouseMod& mod) override { OnMouseDown(x, y, mod); }
    void OnMouseOver(float x, float y, const iplug::igraphics::IMouseMod& mod) override;
    void OnMouseOut() override;
    void OnMouseWheel(float x, float y, const iplug::igraphics::IMouseMod& mod, float d) override;
    bool OnKeyDown(float x, float y, const iplug::IKeyPress& key) override;
    void OnPopupMenuSelection(iplug::igraphics::IPopupMenu* menu, int) override;

private:
    enum class Part
    {
        Background,
        Block,
        Lamp,
        Port, ///< Where a new path starts.
        Plus,
        Split ///< The fork below a plus.
    };

    struct Hit
    {
        Part part = Part::Background;
        std::string id;  ///< Of a block.
        size_t wire = 0; ///< For Part::Plus and Part::Split.
        bool operator==(const Hit&) const = default;
    };

    using IGraphics = iplug::igraphics::IGraphics;
    using IRECT = iplug::igraphics::IRECT;
    using Action = std::function<void()>;

    // ---- Geometry ----
    struct Point
    {
        float x, y;
    };
    [[nodiscard]] float blockWidth() const;
    [[nodiscard]] Point contentSize() const;
    [[nodiscard]] IRECT blockArea(int column, int row) const;
    [[nodiscard]] IRECT blockArea(const RoutingLayout::Block& block) const { return blockArea(block.column, block.row); }
    [[nodiscard]] static bool hasLamp(const std::string& id);
    [[nodiscard]] static IRECT lampArea(const IRECT& block);
    [[nodiscard]] static Point portOf(const IRECT& block) { return {block.R, block.MH()}; }
    [[nodiscard]] Point plusOf(const RoutingLayout::Wire& wire) const;
    [[nodiscard]] Point splitOf(const RoutingLayout::Wire& wire) const;
    [[nodiscard]] Hit hitAt(float x, float y) const;
    /** The wire on which a dragged block would land, or -1. */
    [[nodiscard]] int dropWireAt(float x, float y) const;
    /** The block at which a new path would end, or an empty string. */
    [[nodiscard]] std::string pathTargetAt(float x, float y) const;
    /** Whether the mouse holds something over a place where it cannot be dropped. */
    [[nodiscard]] bool isOverForbiddenPlace() const;
    /** Whether the rules of gtr::placement allow to drop the pressed block there. */
    [[nodiscard]] bool canDropOn(size_t wire) const;
    void limitScroll();
    void showSelected();

    // ---- Content ----
    [[nodiscard]] const gtr::ModuleInfo* typeOf(const std::string& id) const;
    [[nodiscard]] bool isPath(const std::string& id) const;
    [[nodiscard]] std::string titleOf(const std::string& id) const;
    /** The parameter behind the lamp, and whether the lamp is lit. */
    [[nodiscard]] std::string lampAddress(const std::string& id) const;
    [[nodiscard]] bool isActive(const std::string& id) const;
    [[nodiscard]] std::vector<double> shownValues() const;
    void arrange();

    void drawEffectsLoop(IGraphics& graphics, const RoutingLayout::Block& preamp);
    void drawWire(IGraphics& graphics, const RoutingLayout::Wire& wire);
    void drawSplit(IGraphics& graphics, const Point& centre, bool lit);
    void drawBlock(IGraphics& graphics, const RoutingLayout::Block& block);
    void drawPathValues(IGraphics& graphics, const std::string& id, const IRECT& area, const iplug::igraphics::IColor& color);

    // ---- Menus ----
    void addItem(iplug::igraphics::IPopupMenu& target, const std::string& text, Action action, bool isEnabled = true);
    /** Puts the chosen type into a graph and returns its id. A complete amp is given by its preamp and needs the matching power
        amp as well. */
    using ModuleEdit = std::function<std::string(gtr::AudioGraph&, const gtr::ModuleInfo& type, bool isCompleteAmp)>;
    [[nodiscard]] ModuleEdit inserting(std::function<std::string(gtr::AudioGraph&, const gtr::ModuleInfo&)> insert);
    [[nodiscard]] ModuleEdit replacing(const std::string& id);
    /** `old` is the module that will be replaced, if there is one. Types that do not suit the place are left out. */
    void addModuleItems(iplug::igraphics::IPopupMenu& target, const ModuleEdit& edit, const gtr::ModuleInfo* old = nullptr);
    void addSubmenu(const std::string& text, const ModuleEdit& edit, const gtr::ModuleInfo* old = nullptr);
    /** `split` adds a path that ends in front of the given block. */
    using Split = std::function<std::string(gtr::AudioGraph&, const std::string& join)>;
    /** The places at which a path can end that starts in front of `id`. */
    void addSplitItems(iplug::igraphics::IPopupMenu& target, const std::string& id, const Split& split);
    [[nodiscard]] Split splittingBefore(const std::string& id);
    [[nodiscard]] Split splittingInto(const gtr::GraphConnection& connection);
    void openMenu(const IRECT& area);
    void openPlusMenu(const RoutingLayout::Wire& wire);
    void openSplitMenu(const RoutingLayout::Wire& wire);
    void openBlockMenu(const std::string& id, float x, float y);

    EditorHost& host;
    const gtr::AudioGraph graph;
    Scroll& scroll;
    RoutingLayout layout;
    std::vector<double> lastValues;
    std::vector<std::string> misplaced; ///< Blocks that break a rule of gtr::placement, from an older project or preset.
    std::vector<bool> dropAllowed;      ///< For each wire while a block is dragged.

    Hit hovered, pressed;
    bool dragging = false;
    float startX = 0, startY = 0, mouseX = 0, mouseY = 0;

    iplug::igraphics::IPopupMenu menu;
    std::vector<Action> actions;
    bool menuOpen = false;
};

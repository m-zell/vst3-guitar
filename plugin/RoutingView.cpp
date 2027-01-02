#include "IPlug_include_in_plug_hdr.h"
#include "IControls.h"

#include "Drawing.h"
#include "EditorControls.h"
#include "RoutingView.h"
#include "Theme.h"
#include "gtr/graph/GraphEditing.h"
#include "gtr/graph/PlacementRules.h"

#include <algorithm>
#include <cmath>

using namespace iplug;
using namespace igraphics;
using gtr::AudioGraph;
namespace editing = gtr::editing;
namespace placement = gtr::placement;

namespace
{

constexpr float kWidestBlock = 84, kNarrowestBlock = 70, kBlockHeight = 52, kGap = 33, kRowPitch = 70, kMargin = 18;
/** Distance of the vertical parts of a wire from the blocks. The "+" is between them. */
constexpr float kBend = 9;
constexpr float kPlusRadius = 7;
/** From the centre of a "+" down to the fork that splits the signal. */
constexpr float kSplitDistance = 18;

float distance(float x1, float y1, float x2, float y2)
{
    return std::hypot(x1 - x2, y1 - y2);
}

std::string decibelText(double level)
{
    char text[48];
    std::snprintf(text, sizeof text, "%.1f dB", std::round(level * 10) / 10 + 0.0);
    return text;
}

/** A crossed circle: nothing can be dropped here, or something is at a wrong place. */
void drawForbidden(IGraphics& graphics, const IColor& color, float x, float y, float radius)
{
    const auto reach = radius * 0.7f;
    graphics.FillCircle(theme::window, x, y, radius);
    graphics.DrawCircle(color, x, y, radius, nullptr, 1.5f);
    graphics.DrawLine(color, x - reach, y + reach, x + reach, y - reach, nullptr, 1.5f);
}

} // namespace

RoutingView::RoutingView(const IRECT& bounds, EditorHost& editorHost, AudioGraph currentGraph, Scroll& position)
    : IControl(bounds), host(editorHost), graph(std::move(currentGraph)), scroll(position)
{
    for (const auto& problem : placement::problemsOf(graph, host.modules()))
        misplaced.push_back(problem.node);
    arrange();
    limitScroll();
    showSelected();
}

// ================= Content =================

const gtr::ModuleInfo* RoutingView::typeOf(const std::string& id) const
{
    const auto* node = graph.find(id);
    return node != nullptr ? host.modules().find(node->type) : nullptr;
}

bool RoutingView::isPath(const std::string& id) const
{
    const auto* node = graph.find(id);
    return node != nullptr && node->type == editing::kPathType;
}

std::string RoutingView::titleOf(const std::string& id) const
{
    if (id == AudioGraph::kInput)
        return "Input / Tuner";
    if (id == AudioGraph::kMainOutput)
        return "Master Out";
    const auto* node = graph.find(id);
    if (node == nullptr)
        return id;
    const auto* type = typeOf(id);
    return !node->label.empty() || type == nullptr ? node->label : type->name;
}

std::string RoutingView::lampAddress(const std::string& id) const
{
    if (id == AudioGraph::kInput)
        return std::string(gtr::Engine::kTunerId) + "/enabled";
    return id + (isPath(id) ? "/mute" : "/bypass");
}

bool RoutingView::isActive(const std::string& id) const
{
    if (id == AudioGraph::kMainOutput)
        return true;
    const auto value = host.valueOf(lampAddress(id)) >= 0.5;
    return id == AudioGraph::kInput ? value : !value;
}

std::vector<double> RoutingView::shownValues() const
{
    std::vector<double> values{host.valueOf(lampAddress(AudioGraph::kInput)),
                               host.valueOf(std::string(gtr::Engine::kOutputId) + "/level"), host.outputHasClipped() ? 1.0 : 0.0};
    for (const auto& node : graph.nodes())
    {
        values.push_back(host.valueOf(lampAddress(node.id)));
        if (isPath(node.id))
            for (const auto* parameter : {"/level", "/pan", "/invert"})
                values.push_back(host.valueOf(node.id + parameter));
    }
    return values;
}

void RoutingView::arrange()
{
    lastValues = shownValues();
    std::vector<std::string> muted;
    for (const auto& node : graph.nodes())
        if (isPath(node.id) && !isActive(node.id))
            muted.push_back(node.id);
    layout = RoutingLayout::of(graph, muted);
}

void RoutingView::refresh()
{
    if (shownValues() == lastValues)
        return;
    arrange();
    SetDirty(false);
}

// ================= Geometry =================

float RoutingView::blockWidth() const
{
    // Long chains get narrower blocks first and scroll when that is not enough
    const auto fitting = (mRECT.W() - 2 * kMargin + kGap) / float(layout.columns) - kGap;
    return std::clamp(fitting, kNarrowestBlock, kWidestBlock);
}

RoutingView::Point RoutingView::contentSize() const
{
    return {float(layout.columns) * (blockWidth() + kGap) - kGap + 2 * kMargin,
            float(layout.rows) * kRowPitch - (kRowPitch - kBlockHeight) + 2 * kMargin};
}

IRECT RoutingView::blockArea(int column, int row) const
{
    // Few rows are centred, more start at the top
    const auto height = float(layout.rows) * kRowPitch - (kRowPitch - kBlockHeight);
    const auto top = mRECT.T + std::max(kMargin, (mRECT.H() - height) * 0.5f);
    const auto left = mRECT.L + kMargin + float(column) * (blockWidth() + kGap) - scroll.x;
    return IRECT::MakeXYWH(left, top + float(row) * kRowPitch - scroll.y, blockWidth(), kBlockHeight);
}

bool RoutingView::hasLamp(const std::string& id)
{
    return id != AudioGraph::kMainOutput;
}

IRECT RoutingView::lampArea(const IRECT& block)
{
    return block.GetFromTRHC(20, 20);
}

RoutingView::Point RoutingView::plusOf(const RoutingLayout::Wire& wire) const
{
    // On the part of the wire that belongs to this connection alone
    const auto lane = blockArea(wire.fromColumn, wire.lane).MH();
    if (wire.lane == wire.fromRow && wire.lane != wire.toRow)
        return {blockArea(wire.toColumn, 0).L - kGap * 0.5f, lane};
    return {blockArea(wire.fromColumn, 0).R + kGap * 0.5f, lane};
}

RoutingView::Point RoutingView::splitOf(const RoutingLayout::Wire& wire) const
{
    const auto plus = plusOf(wire);
    return {plus.x, plus.y + kSplitDistance};
}

RoutingView::Hit RoutingView::hitAt(float x, float y) const
{
    for (const auto& block : layout.blocks)
    {
        const auto area = blockArea(block);
        const auto port = portOf(area);
        if (block.id != AudioGraph::kMainOutput && distance(x, y, port.x, port.y) < 8)
            return {Part::Port, block.id};
        if (hasLamp(block.id) && lampArea(area).Contains(x, y))
            return {Part::Lamp, block.id};
        if (area.Contains(x, y))
            return {Part::Block, block.id};
    }
    for (size_t i = 0; i < layout.wires.size(); ++i)
    {
        const auto plus = plusOf(layout.wires[i]);
        if (distance(x, y, plus.x, plus.y) < kSplitDistance * 0.5f)
            return {Part::Plus, {}, i};
        const auto split = splitOf(layout.wires[i]);
        if (distance(x, y, split.x, split.y) < kSplitDistance * 0.5f)
            return {Part::Split, {}, i};
    }
    return {};
}

int RoutingView::dropWireAt(float x, float y) const
{
    auto best = -1;
    auto bestDistance = 55.0f;
    for (size_t i = 0; i < layout.wires.size(); ++i)
    {
        const auto& connection = layout.wires[i].connection;
        if (connection.from == pressed.id || connection.to == pressed.id)
            continue;
        const auto plus = plusOf(layout.wires[i]);
        if (const auto d = distance(x, y, plus.x, plus.y); d < bestDistance)
        {
            best = int(i);
            bestDistance = d;
        }
    }
    return best;
}

std::string RoutingView::pathTargetAt(float x, float y) const
{
    for (const auto& block : layout.blocks)
        if (blockArea(block).GetPadded(8).Contains(x, y))
        {
            auto changed = graph;
            if (!editing::addPath(changed, host.modules(), pressed.id, block.id).empty() &&
                placement::isAllowed(graph, changed, host.modules()))
                return block.id;
        }
    return {};
}

bool RoutingView::isOverForbiddenPlace() const
{
    if (!dragging)
        return false;
    if (pressed.part == Part::Block)
    {
        const auto wire = dropWireAt(mouseX, mouseY);
        return wire >= 0 && !dropAllowed[size_t(wire)];
    }
    return pressed.part == Part::Port && pathTargetAt(mouseX, mouseY).empty() &&
           std::any_of(layout.blocks.begin(), layout.blocks.end(), [this](const RoutingLayout::Block& block)
                       { return block.id != pressed.id && blockArea(block).GetPadded(8).Contains(mouseX, mouseY); });
}

bool RoutingView::canDropOn(size_t wire) const
{
    auto changed = graph;
    if (!editing::moveInto(changed, pressed.id, layout.wires[wire].connection))
        return true; // it is already there, so nothing happens
    return placement::isAllowed(graph, changed, host.modules(), pressed.id);
}

void RoutingView::limitScroll()
{
    const auto size = contentSize();
    scroll.x = std::clamp(scroll.x, 0.0f, std::max(0.0f, size.x - mRECT.W()));
    scroll.y = std::clamp(scroll.y, 0.0f, std::max(0.0f, size.y - mRECT.H()));
}

void RoutingView::showSelected()
{
    const auto* block = layout.find(host.selected());
    if (block == nullptr)
        return;
    const auto area = blockArea(*block).GetPadded(kMargin);
    scroll.x += std::max(0.0f, area.R - mRECT.R) - std::max(0.0f, mRECT.L - area.L);
    scroll.y += std::max(0.0f, area.B - mRECT.B) - std::max(0.0f, mRECT.T - area.T);
    limitScroll();
}

// ================= Drawing =================

void RoutingView::Draw(IGraphics& graphics)
{
    graphics.FillRect(theme::canvas, mRECT);
    const auto upper = mRECT.GetFromTop(14);
    graphics.PathRect(upper);
    graphics.PathFill(IPattern::CreateLinearGradient(upper, EDirection::Vertical, {{theme::edgeDark, 0}, {theme::canvas, 1}}));
    graphics.PathClipRegion(mRECT);
    for (auto y = mRECT.T + 14; y < mRECT.B; y += 20)
        for (auto x = mRECT.L + 14; x < mRECT.R; x += 20)
            graphics.FillRect(theme::grid, IRECT(x, y, x + 1.5f, y + 1.5f));

    for (const auto& block : layout.blocks)
        if (const auto* type = typeOf(block.id); type != nullptr && type->category == gtr::ModuleCategory::Preamp)
            drawEffectsLoop(graphics, block);

    // Silent wires first, so that they never cover one that carries sound
    const auto carriesSound = [this](const RoutingLayout::Wire& wire)
    { return layout.find(wire.connection.from)->audible && layout.find(wire.connection.to)->audible; };
    for (const auto sounding : {false, true})
        for (const auto& wire : layout.wires)
            if (carriesSound(wire) == sounding)
                drawWire(graphics, wire);
    for (const auto& block : layout.blocks)
        drawBlock(graphics, block);

    const auto dropWire = dragging && pressed.part == Part::Block ? dropWireAt(mouseX, mouseY) : -1;
    for (size_t i = 0; i < layout.wires.size(); ++i)
    {
        const auto plus = plusOf(layout.wires[i]);
        if (dragging && pressed.part == Part::Block && !dropAllowed[i])
        {
            drawForbidden(graphics, int(i) == dropWire ? theme::clip : theme::outline, plus.x, plus.y, kPlusRadius);
            continue;
        }
        const auto lit = int(i) == dropWire || (!dragging && hovered == Hit{Part::Plus, {}, i});
        const auto radius = lit ? kPlusRadius + 2 : kPlusRadius;
        graphics.FillCircle(lit ? theme::accent : theme::window, plus.x, plus.y, radius);
        graphics.DrawCircle(lit ? theme::accent : theme::outline, plus.x, plus.y, radius);
        const auto& color = lit ? theme::window : theme::dimmed;
        graphics.DrawLine(color, plus.x - 3.5f, plus.y, plus.x + 3.5f, plus.y, nullptr, 1.5f);
        graphics.DrawLine(color, plus.x, plus.y - 3.5f, plus.x, plus.y + 3.5f, nullptr, 1.5f);
        drawSplit(graphics, splitOf(layout.wires[i]), !dragging && hovered == Hit{Part::Split, {}, i});
    }

    if (dragging && pressed.part == Part::Block)
    {
        const auto ghost = IRECT::MakeXYWH(mouseX - kWidestBlock * 0.5f, mouseY + 14, kWidestBlock, 28);
        graphics.FillRoundRect(theme::raisedHover, ghost, 5);
        graphics.DrawRoundRect(theme::accent, ghost, 5);
        const auto font = theme::font(13);
        graphics.DrawText(font, fitText(graphics, font, titleOf(pressed.id), ghost.W() - 8).c_str(), ghost);
    }
    else if (dragging && pressed.part == Part::Port)
        if (const auto* source = layout.find(pressed.id))
        {
            const auto start = portOf(blockArea(*source));
            const auto reach = std::max(30.0f, std::abs(mouseX - start.x) * 0.5f);
            graphics.PathMoveTo(start.x, start.y);
            graphics.PathCubicBezierTo(start.x + reach, start.y, mouseX - reach, mouseY, mouseX, mouseY);
            graphics.PathStroke(theme::accent, 2.5f);
            graphics.FillCircle(theme::accent, mouseX, mouseY, 4);
        }

    if (isOverForbiddenPlace())
        drawForbidden(graphics, theme::clip, mouseX + (pressed.part == Part::Block ? kWidestBlock * 0.5f : 14), mouseY + 14, 9);

    // Bars that show which part is visible
    const auto size = contentSize();
    if (size.x > mRECT.W() + 1)
        graphics.FillRoundRect(
            theme::outline,
            IRECT::MakeXYWH(mRECT.L + scroll.x / size.x * mRECT.W(), mRECT.B - 6, mRECT.W() / size.x * mRECT.W(), 4), 2);
    if (size.y > mRECT.H() + 1)
        graphics.FillRoundRect(
            theme::outline,
            IRECT::MakeXYWH(mRECT.R - 6, mRECT.T + scroll.y / size.y * mRECT.H(), 4, mRECT.H() / size.y * mRECT.H()), 2);
    graphics.PathClipRegion();
}

void RoutingView::drawEffectsLoop(IGraphics& graphics, const RoutingLayout::Block& preamp)
{
    const auto* power = layout.find(editing::powerAmpOf(graph, host.modules(), preamp.id));
    if (power == nullptr)
        return;
    const auto start = blockArea(preamp), end = blockArea(*power);
    auto area = IRECT(start.R, std::min(start.T, end.T), end.L, std::max(start.B, end.B));
    for (const auto& id : editing::effectsLoopOf(graph, host.modules(), preamp.id))
        if (const auto* block = layout.find(id))
        {
            area.T = std::min(area.T, blockArea(*block).T);
            area.B = std::max(area.B, blockArea(*block).B);
        }
    area = area.GetVPadded(6);
    graphics.FillRect(theme::loopFill, area);
    graphics.DrawLine(theme::loopFrame, area.L, area.T, area.R, area.T);
    graphics.DrawLine(theme::loopFrame, area.L, area.B, area.R, area.B);
    graphics.DrawText(theme::font(11, theme::accent), "LOOP", IRECT(start.R, start.MH() - 24, start.R + kGap, start.MH() - 10));
}

void RoutingView::drawWire(IGraphics& graphics, const RoutingLayout::Wire& wire)
{
    const auto from = blockArea(wire.fromColumn, wire.fromRow), to = blockArea(wire.toColumn, wire.toRow);
    const auto lane = blockArea(wire.fromColumn, wire.lane).MH();
    const auto sounds = layout.find(wire.connection.from)->audible && layout.find(wire.connection.to)->audible;

    std::vector<Point> corners{{from.R, from.MH()}};
    const auto down = from.R + kBend, up = to.L - kBend;
    if (wire.lane != wire.fromRow)
        corners.insert(corners.end(), {{down, from.MH()}, {down, lane}});
    if (wire.lane != wire.toRow)
        corners.insert(corners.end(), {{up, lane}, {up, to.MH()}});
    corners.push_back({to.L, to.MH()});

    graphics.PathMoveTo(corners[0].x, corners[0].y);
    for (size_t i = 1; i + 1 < corners.size(); ++i)
    {
        // Round off the corner with a curve from shortly before to shortly after it
        const auto& corner = corners[i];
        const auto towards = [&corner](const Point& other)
        {
            const auto length = std::max(1.0f, distance(corner.x, corner.y, other.x, other.y));
            const auto step = std::min(6.0f, length * 0.5f) / length;
            return Point{corner.x + (other.x - corner.x) * step, corner.y + (other.y - corner.y) * step};
        };
        const auto before = towards(corners[i - 1]), after = towards(corners[i + 1]);
        graphics.PathLineTo(before.x, before.y);
        graphics.PathQuadraticBezierTo(corner.x, corner.y, after.x, after.y);
    }
    graphics.PathLineTo(corners.back().x, corners.back().y);
    IStrokeOptions keepPath;
    keepPath.mPreserve = true;
    graphics.PathStroke(theme::edgeDark, sounds ? 5.0f : 4.0f, keepPath);
    graphics.PathStroke(sounds ? theme::wire : theme::wireSilent, sounds ? 2.0f : 1.5f);
}

void RoutingView::drawSplit(IGraphics& graphics, const Point& centre, bool lit)
{
    const auto [x, y] = centre;
    graphics.FillCircle(lit ? theme::accent : theme::window, x, y, lit ? kPlusRadius + 2 : kPlusRadius);
    graphics.DrawCircle(lit ? theme::accent : theme::outline, x, y, lit ? kPlusRadius + 2 : kPlusRadius);
    for (const auto side : {-1.0f, 1.0f})
    {
        graphics.PathMoveTo(x - 4.5f, y);
        graphics.PathLineTo(x - 2, y);
        graphics.PathCubicBezierTo(x + 0.5f, y, x, y + side * 3, x + 2.5f, y + side * 3);
        graphics.PathLineTo(x + 4.5f, y + side * 3);
        graphics.PathStroke(lit ? theme::window : theme::dimmed, 1.4f);
    }
}

void RoutingView::drawBlock(IGraphics& graphics, const RoutingLayout::Block& block)
{
    const auto area = blockArea(block);
    if (!area.Intersects(mRECT))
        return;
    const auto isTuner = block.id == AudioGraph::kInput, isOutput = block.id == AudioGraph::kMainOutput;
    const auto* type = typeOf(block.id);
    const auto active = isActive(block.id);
    const auto isSelected = block.id == host.selected() || (isTuner && host.selected() == gtr::Engine::kTunerId);
    const auto isHovered = !dragging && hovered.id == block.id && hovered.part != Part::Background;
    const auto isTarget = dragging && pressed.part == Part::Port && pathTargetAt(mouseX, mouseY) == block.id;
    const auto lively = active && block.audible;

    const auto& color =
        isOutput || type == nullptr ? theme::categoryColor(gtr::ModuleCategory::Utility) : theme::categoryColor(type->category);
    const auto clipped = isOutput && host.outputHasClipped();
    const auto& mark = clipped ? theme::clip : lively ? color : theme::outline;
    if (isSelected || isTarget)
        drawing::glowAround(graphics, area, 6, theme::accent);
    else
        drawing::dropShadow(graphics, area, 6);
    graphics.FillRoundRect(mark, area, 6);
    const auto face = area.GetReducedFromTop(4);
    graphics.FillRoundRect(isHovered ? theme::raised : theme::panelBottom, face, 2, 2, 6, 6);
    // The coloured edge shines onto the face
    const auto shine = face.GetFromTop(face.H() * 0.6f);
    graphics.PathRect(shine);
    graphics.PathFill(IPattern::CreateLinearGradient(shine, EDirection::Vertical,
                                                     {{mark.WithOpacity(lively ? 0.3f : 0.15f), 0}, {mark.WithOpacity(0), 1}}));
    graphics.DrawRoundRect(isSelected || isTarget ? theme::accent : theme::outline, area, 6, nullptr,
                           isSelected || isTarget ? 2.0f : 1.0f);

    if (hasLamp(block.id))
    {
        const auto lamp = lampArea(area);
        const auto lampX = lamp.MW() - 1, lampY = lamp.MH() + 3;
        const auto lampHovered = !dragging && hovered == Hit{Part::Lamp, block.id};
        drawing::lamp(graphics, lampX, lampY, 4, theme::accent, lively, lampHovered);
        if (active && !lively) // on, but in a path without sound
            graphics.FillCircle(theme::accentDeep, lampX, lampY, 3);
    }

    // The name in one or two lines, broken at a space or slash
    const auto& textColor = lively ? theme::text : theme::dimmed;
    const auto font = theme::strongFont(13.5f, textColor);
    const auto title = titleOf(block.id);
    const auto width = area.W() - 10;
    const auto fits = [&](const std::string& text)
    {
        IRECT measured;
        return graphics.MeasureText(font, text.c_str(), measured) <= width;
    };
    const auto texts = area.GetReducedFromTop(17).GetReducedFromBottom(5);
    const auto hasValues = isPath(block.id) || isOutput;
    if (hasValues || fits(title))
        graphics.DrawText(font, fitText(graphics, font, title, width).c_str(), hasValues ? texts.GetFromTop(15) : texts);
    else
    {
        auto split = title.size();
        for (size_t i = 1; i < title.size(); ++i)
            if ((title[i - 1] == ' ' || title[i - 1] == '/' || title[i - 1] == '-') && fits(title.substr(0, i)))
                split = i;
        if (split == title.size())
            graphics.DrawText(font, fitText(graphics, font, title, width).c_str(), texts);
        else
        {
            graphics.DrawText(font, title.substr(0, split).c_str(), texts.GetFromTop(15));
            graphics.DrawText(font, fitText(graphics, font, title.substr(split), width).c_str(), texts.GetFromBottom(15));
        }
    }
    if (isOutput)
        graphics.DrawText(theme::font(12, clipped ? theme::clip : theme::dimmed),
                          clipped ? "CLIP" : decibelText(host.valueOf(std::string(gtr::Engine::kOutputId) + "/level")).c_str(),
                          texts.GetFromBottom(15));
    else if (hasValues)
        drawPathValues(graphics, block.id, texts.GetFromBottom(15), theme::dimmed);

    // A rig from before the rules, or an effect behind the speaker. That is unusual for a guitar rig, but useful for effects that
    // a studio would add to the recorded sound
    if (std::find(misplaced.begin(), misplaced.end(), block.id) != misplaced.end())
        drawForbidden(graphics, theme::clip, area.MW(), area.T - 9, 6);
    else if (type != nullptr && type->category == gtr::ModuleCategory::Effect &&
             editing::isBehindCabinet(graph, host.modules(), block.id))
        graphics.DrawText(theme::font(10.5f, theme::dimmed), "BEHIND SPEAKER", area.GetFromTop(14).GetVShifted(-15));

    // Sends to the auxiliary outputs
    std::string sends;
    for (const auto& connection : graph.connections())
        if (connection.from == block.id)
            if (const auto bus = AudioGraph::outputBus(connection.to); bus > 0)
                sends += (sends.empty() ? "Aux " : ", ") + std::to_string(bus);
#ifndef AU_API
    if (!sends.empty())
    {
        const auto tag = area.GetFromBottom(13).GetVShifted(12).GetMidHPadded(24 + float(sends.size()));
        graphics.FillRoundRect(theme::accentDark, tag, 4);
        graphics.DrawText(theme::font(11.5f), sends.c_str(), tag);
    }
#endif

    if (!isOutput)
    {
        const auto port = portOf(area);
        const auto lit =
            (!dragging && hovered == Hit{Part::Port, block.id}) || (dragging && pressed == Hit{Part::Port, block.id});
        graphics.FillCircle(lit ? theme::accent : theme::dimmed, port.x, port.y, lit ? 6.0f : 3.5f);
    }
}

void RoutingView::drawPathValues(IGraphics& graphics, const std::string& id, const IRECT& area, const IColor& color)
{
    const auto pan = std::round(host.valueOf(id + "/pan"));
    std::string values = isActive(id) ? decibelText(host.valueOf(id + "/level")) : "Muted";
    if (pan != 0)
        values += (pan < 0 ? " L" : " R") + std::to_string(int(std::abs(pan)));
    if (host.valueOf(id + "/invert") >= 0.5)
        values += " \xC3\x98"; // the usual sign for inverted phase
    const auto font = theme::font(12, color);
    graphics.DrawText(font, fitText(graphics, font, values, area.W() - 6).c_str(), area);
}

// ================= Mouse and keyboard =================

void RoutingView::OnMouseDown(float x, float y, const IMouseMod& mod)
{
    pressed = hitAt(x, y);
    dragging = false;
    startX = mouseX = x;
    startY = mouseY = y;
    if (mod.R && !pressed.id.empty())
        openBlockMenu(pressed.id, x, y);
    else if (mod.R && pressed.part == Part::Plus)
        openPlusMenu(layout.wires[pressed.wire]);
    else if (mod.R && pressed.part == Part::Split)
        openSplitMenu(layout.wires[pressed.wire]);
}

void RoutingView::OnMouseDrag(float x, float y, float dX, float dY, const IMouseMod& mod)
{
    if (mod.R || menuOpen)
        return;
    mouseX = x;
    mouseY = y;
    if (!dragging && distance(x, y, startX, startY) < 5)
        return;
    if (pressed.part == Part::Lamp) // the lamp is part of the block when it is dragged
        pressed.part = Part::Block;
    if (pressed.part == Part::Split) // the path starts where the connection does
        pressed = {Part::Port, layout.wires[pressed.wire].connection.from};
    const auto isModule = graph.find(pressed.id) != nullptr;
    if (!dragging && pressed.part == Part::Block && isModule)
    {
        dropAllowed.clear();
        for (size_t i = 0; i < layout.wires.size(); ++i)
            dropAllowed.push_back(canDropOn(i));
    }
    dragging = pressed.part == Part::Port || pressed.part == Part::Background || (pressed.part == Part::Block && isModule);
    if (pressed.part == Part::Background)
    {
        scroll.x -= dX;
        scroll.y -= dY;
        limitScroll();
    }
    SetDirty(false);
}

void RoutingView::OnMouseUp(float x, float y, const IMouseMod& mod)
{
    const auto wasDragging = std::exchange(dragging, false);
    SetDirty(false);
    if (mod.R || menuOpen)
        return;

    if (wasDragging && pressed.part == Part::Block)
    {
        if (const auto wire = dropWireAt(x, y); wire >= 0 && canDropOn(size_t(wire)))
            host.changeRouting([id = pressed.id, target = layout.wires[size_t(wire)].connection](AudioGraph& changed)
                               { return editing::moveInto(changed, id, target) ? id : std::string(); });
        return;
    }
    if (wasDragging && pressed.part == Part::Port)
    {
        if (const auto target = pathTargetAt(x, y); !target.empty())
            host.changeRouting([this, id = pressed.id, target](AudioGraph& changed)
                               { return editing::addPath(changed, host.modules(), id, target); });
        return;
    }
    if (wasDragging || hitAt(x, y) != pressed)
        return;

    switch (pressed.part)
    {
        case Part::Lamp: host.toggle(lampAddress(pressed.id)); break;
        case Part::Plus: openPlusMenu(layout.wires[pressed.wire]); break;
        case Part::Split: openSplitMenu(layout.wires[pressed.wire]); break;
        case Part::Block:
        case Part::Port: host.select(pressed.id == AudioGraph::kInput ? gtr::Engine::kTunerId : pressed.id); break;
        case Part::Background: break;
    }
}

void RoutingView::OnMouseOver(float x, float y, const IMouseMod& mod)
{
    IControl::OnMouseOver(x, y, mod);
    if (auto hit = hitAt(x, y); hit != hovered)
    {
        hovered = std::move(hit);
        SetDirty(false);
    }
}

void RoutingView::OnMouseOut()
{
    hovered = {};
    IControl::OnMouseOut();
}

void RoutingView::OnMouseWheel(float, float, const IMouseMod& mod, float d)
{
    const auto before = scroll;
    if (!mod.S)
        scroll.y -= d * 30;
    limitScroll();
    if (mod.S || scroll.y == before.y)
        scroll.x -= d * 30;
    limitScroll();
    SetDirty(false);
}

bool RoutingView::OnKeyDown(float, float, const IKeyPress& key)
{
    if (key.VK != kVK_DELETE && key.VK != kVK_BACK)
        return false;
    const auto id = host.selected();
    if (!placement::canRemove(graph, host.modules(), id))
        return false;
    host.changeRouting([id](AudioGraph& changed) { return editing::remove(changed, id) ? id : std::string(); });
    return true;
}

// ================= Menus =================

void RoutingView::addItem(IPopupMenu& target, const std::string& text, Action action, bool isEnabled)
{
    target.AddItem(new IPopupMenu::Item(text.c_str(), isEnabled ? IPopupMenu::Item::kNoFlags : IPopupMenu::Item::kDisabled,
                                        int(actions.size())));
    actions.push_back(std::move(action));
}

void RoutingView::addModuleItems(IPopupMenu& target, const ModuleEdit& edit, const gtr::ModuleInfo* old)
{
    using enum gtr::ModuleCategory;
    const auto isAllowed = [&](const gtr::ModuleInfo& type, bool isCompleteAmp)
    {
        auto changed = graph;
        return !edit(changed, type, isCompleteAmp).empty() && placement::isAllowed(graph, changed, host.modules());
    };

    // A power amp comes and goes with its amp or path and can only be exchanged. Alone it is offered where an older rig lacks one
    const auto repairs = [&](const gtr::ModuleInfo& type)
    {
        auto changed = graph;
        return !edit(changed, type, false).empty() &&
               placement::problemsOf(changed, host.modules()).size() < placement::problemsOf(graph, host.modules()).size();
    };
    const auto replacesPowerAmp = old != nullptr && old->category == PowerAmp;

    const auto all = host.modules().modules();
    for (const auto category : {Effect, Amplifier, Preamp, PowerAmp, Cabinet, Utility})
    {
        auto isFirst = true;
        const auto add = [&](const std::string& name, const gtr::ModuleInfo& type, bool isCompleteAmp)
        {
            if (!isAllowed(type, isCompleteAmp))
                return;
            if (std::exchange(isFirst, false))
                target.AddItem(theme::categoryName(category), -1, IPopupMenu::Item::kTitle);
            addItem(target, name, [this, edit, type, isCompleteAmp]
                    { host.changeRouting([&](AudioGraph& changed) { return edit(changed, type, isCompleteAmp); }); });
        };
        for (const auto& type : all)
        {
            if (old != nullptr && old->typeId == type.typeId)
                continue;
            if (replacesPowerAmp ? category != PowerAmp : type.category == PowerAmp && !repairs(type))
                continue;
            if (type.category == category)
                add(type.name, type, false);
            // Preamp and power amp in one step
            if (category == Amplifier && !type.powerAmp.empty())
                add(type.ampName, type, true);
        }
    }
}

RoutingView::ModuleEdit RoutingView::inserting(std::function<std::string(AudioGraph&, const gtr::ModuleInfo&)> insert)
{
    return [this, insert = std::move(insert)](AudioGraph& changed, const gtr::ModuleInfo& type, bool isCompleteAmp)
    {
        const auto id = insert(changed, type);
        return isCompleteAmp && !id.empty() ? editing::completeAmp(changed, host.modules(), id) : id;
    };
}

RoutingView::ModuleEdit RoutingView::replacing(const std::string& id)
{
    const auto* oldType = typeOf(id);
    const auto isPreamp = oldType != nullptr && oldType->category == gtr::ModuleCategory::Preamp;
    return [this, id, isPreamp](AudioGraph& changed, const gtr::ModuleInfo& type, bool isCompleteAmp)
    {
        if (isCompleteAmp && isPreamp)
            return editing::replaceAmp(changed, host.modules(), id, type);
        const auto newId = editing::replace(changed, host.modules(), id, type);
        return isCompleteAmp ? editing::completeAmp(changed, host.modules(), newId) : newId;
    };
}

void RoutingView::addSubmenu(const std::string& text, const ModuleEdit& edit, const gtr::ModuleInfo* old)
{
    auto* submenu = new IPopupMenu(); // the menu deletes it
    addModuleItems(*submenu, edit, old);
    menu.AddItem(text.c_str(), submenu)->SetEnabled(submenu->NItems() > 0);
}

bool RoutingView::canReplace(const std::string& nodeId)
{
    IPopupMenu choices;
    actions.clear();
    addModuleItems(choices, replacing(nodeId), typeOf(nodeId));
    return choices.NItems() > 0;
}

RoutingView::Split RoutingView::splittingBefore(const std::string& id)
{
    return [this, id](AudioGraph& changed, const std::string& join)
    { return editing::splitBefore(changed, host.modules(), id, join); };
}

RoutingView::Split RoutingView::splittingInto(const gtr::GraphConnection& connection)
{
    return [this, from = connection.from](AudioGraph& changed, const std::string& join)
    { return editing::addPath(changed, host.modules(), from, join); };
}

void RoutingView::addSplitItems(IPopupMenu& target, const std::string& id, const Split& split)
{
    const auto add = [&](const std::string& text, const std::string& join)
    {
        addItem(target, text,
                [this, split, join] { host.changeRouting([&](AudioGraph& changed) { return split(changed, join); }); });
    };

    // Most paths run to the end, so that is the first choice
    target.AddItem("New parallel path from here to", -1, IPopupMenu::Item::kTitle);
    add("The end (Master Out)", AudioGraph::kMainOutput);
    auto joins = editing::joinsFor(graph, id);
    joins.pop_back(); // the main output
    std::erase_if(joins,
                  [&](const std::string& join)
                  {
                      auto changed = graph;
                      return split(changed, join).empty() || !placement::isAllowed(graph, changed, host.modules());
                  });
    if (!joins.empty())
        target.AddItem("or only up to", -1, IPopupMenu::Item::kTitle);
    for (const auto& join : joins)
        add("Before " + titleOf(join), join);
}

void RoutingView::openSplitMenu(const RoutingLayout::Wire& wire)
{
    menu.Clear();
    actions.clear();
    addSplitItems(menu, wire.connection.to, splittingInto(wire.connection));
    const auto split = splitOf(wire);
    openMenu(IRECT(split.x - 9, split.y - 9, split.x + 9, split.y + 9));
}

void RoutingView::openSplitMenu(const std::string& nodeId, const IRECT& area)
{
    menu.Clear();
    actions.clear();
    addSplitItems(menu, nodeId, splittingBefore(nodeId));
    openMenu(area);
}

void RoutingView::openMenu(const IRECT& area)
{
    menuOpen = true;
    GetUI()->CreatePopupMenu(*this, menu, area);
}

void RoutingView::OnPopupMenuSelection(IPopupMenu* chosenMenu, int)
{
    menuOpen = false;
    const auto* item = chosenMenu != nullptr ? chosenMenu->GetChosenItem() : nullptr;
    if (item == nullptr || item->GetTag() < 0 || item->GetTag() >= int(actions.size()))
        return;
    const auto action = actions[size_t(item->GetTag())];
    action();
}

void RoutingView::openPlusMenu(const RoutingLayout::Wire& wire)
{
    menu.Clear();
    actions.clear();
    const auto connection = wire.connection;
    if (const auto preamp = editing::loopAround(graph, host.modules(), connection); !preamp.empty())
        menu.AddItem(("Effects loop of " + titleOf(preamp)).c_str(), -1, IPopupMenu::Item::kTitle);
    addModuleItems(menu, inserting([connection](AudioGraph& changed, const gtr::ModuleInfo& type)
                                   { return editing::insertInto(changed, connection, type); }));
    menu.AddSeparator();
    auto* paths = new IPopupMenu(); // the menu deletes it
    addSplitItems(*paths, connection.to, splittingInto(connection));
    menu.AddItem("Split the Signal Here", paths);
    auto disconnected = graph;
    disconnected.disconnect(connection.from, connection.to);
    addItem(
        menu, "Remove this connection",
        [this, connection]
        {
            host.changeRouting([&](AudioGraph& changed)
                               { return changed.disconnect(connection.from, connection.to) ? host.selected() : std::string(); });
        },
        editing::canDisconnect(graph, connection) && placement::isAllowed(graph, disconnected, host.modules()));
    const auto plus = plusOf(wire);
    openMenu(IRECT(plus.x - 9, plus.y - 9, plus.x + 9, plus.y + 9));
}

void RoutingView::openReplaceMenu(const std::string& nodeId, const IRECT& area)
{
    menu.Clear();
    actions.clear();
    addModuleItems(menu, replacing(nodeId), typeOf(nodeId));
    openMenu(area);
}

void RoutingView::openBlockMenu(const std::string& id, float x, float y)
{
    menu.Clear();
    actions.clear();
    const auto isModule = graph.find(id) != nullptr;
    const auto change = [this](std::function<std::string(AudioGraph&)> edit)
    { return [this, edit = std::move(edit)] { host.changeRouting(edit); }; };

    if (isModule)
    {
        host.select(id);
        addItem(menu, isPath(id) ? (isActive(id) ? "Mute" : "Unmute") : (isActive(id) ? "Bypass" : "Switch On"),
                [this, id] { host.toggle(lampAddress(id)); });
        addSubmenu("Replace With", replacing(id), typeOf(id));
    }
    if (id != AudioGraph::kInput)
        addSubmenu("Insert Before", inserting([id](AudioGraph& changed, const gtr::ModuleInfo& type)
                                              { return editing::insertBefore(changed, id, type); }));
    if (id != AudioGraph::kMainOutput)
        addSubmenu("Insert After", inserting([id](AudioGraph& changed, const gtr::ModuleInfo& type)
                                             { return editing::insertAfter(changed, id, type); }));
    if (isModule)
    {
        const auto inPath = editing::isInParallelPath(graph, id);
        auto withoutPath = graph;
        editing::removePath(withoutPath, id);
        auto doubled = graph;
        editing::duplicatePath(doubled, host.modules(), id);
        menu.AddSeparator();
        auto* paths = new IPopupMenu(); // the menu deletes it
        addSplitItems(*paths, id, splittingBefore(id));
        menu.AddItem("Split the Signal Before", paths);
        addItem(menu, inPath ? "Duplicate Path" : "Duplicate in Parallel",
                change([this, id](AudioGraph& changed) { return editing::duplicatePath(changed, host.modules(), id); }),
                placement::isAllowed(graph, doubled, host.modules()));
        menu.AddSeparator();
        addItem(menu, "Remove", change([id](AudioGraph& changed) { return editing::remove(changed, id) ? id : std::string(); }),
                placement::canRemove(graph, host.modules(), id));
        addItem(menu, "Remove Path",
                change([id](AudioGraph& changed) { return editing::removePath(changed, id) ? id : std::string(); }),
                inPath && placement::isAllowed(graph, withoutPath, host.modules()));
    }
    openMenu(IRECT(x, y, x, y));
}

#include "RoutingLayout.h"

#include <algorithm>
#include <functional>
#include <map>
#include <set>

using gtr::AudioGraph;

namespace
{

/** Remembers which cells of the grid are in use, and by which block. The way behind a block belongs to that block. */
class Grid
{
public:
    [[nodiscard]] bool isFree(int row, int firstColumn, int lastColumn, const std::string& user) const
    {
        for (int column = firstColumn; column <= lastColumn; ++column)
            if (const auto cell = cells.find({row, column}); cell != cells.end() && cell->second != user)
                return false;
        return true;
    }

    /** Empty for a free cell. */
    [[nodiscard]] std::string userAt(int row, int column) const
    {
        const auto cell = cells.find({row, column});
        return cell != cells.end() ? cell->second : std::string();
    }

    void occupy(int row, int firstColumn, int lastColumn, const std::string& user)
    {
        for (int column = firstColumn; column <= lastColumn; ++column)
            cells[{row, column}] = user;
    }

private:
    std::map<std::pair<int, int>, std::string> cells;
};

} // namespace

RoutingLayout RoutingLayout::of(const AudioGraph& graph, const std::vector<std::string>& mutedNodes)
{
    std::map<std::string, std::vector<std::string>> targets, sources;
    std::vector<gtr::GraphConnection> connections;
    std::set<std::string> audible;
    for (const auto& connection : graph.connections())
        if (AudioGraph::outputBus(connection.to) <= 0)
        {
            connections.push_back(connection);
            targets[connection.from].push_back(connection.to);
            sources[connection.to].push_back(connection.from);
        }
        else
            audible.insert(connection.from);

    // Order of processing in which a whole path comes before the next one: a depth-first search from behind
    std::vector<std::string> order;
    std::set<std::string> visited;
    const std::function<void(const std::string&)> visit = [&](const std::string& id)
    {
        if (!visited.insert(id).second)
            return;
        const auto& next = targets[id];
        for (auto target = next.rbegin(); target != next.rend(); ++target)
            visit(*target);
        order.push_back(id);
    };
    for (auto node = graph.nodes().rbegin(); node != graph.nodes().rend(); ++node)
        if (sources[node->id].empty())
            visit(node->id);
    visit(AudioGraph::kInput);
    std::erase(order, std::string(AudioGraph::kMainOutput));
    std::reverse(order.begin(), order.end());

    // The column is the longest way from the input, and the output comes last
    std::map<std::string, int> column, row;
    RoutingLayout layout;
    for (const auto& id : order)
    {
        column[id] = id == AudioGraph::kInput ? 0 : 1;
        for (const auto& source : sources[id])
            column[id] = std::max(column[id], column[source] + 1);
        layout.columns = std::max(layout.columns, column[id] + 1);
    }
    order.emplace_back(AudioGraph::kMainOutput);
    column[AudioGraph::kMainOutput] = layout.columns++;

    Grid grid;
    for (const auto& id : order)
    {
        // Continue the topmost path that arrives here
        const std::string* source = nullptr;
        for (const auto& candidate : sources[id])
            if (source == nullptr || row[candidate] < row[*source])
                source = &candidate;
        const auto first = source != nullptr ? column[*source] + 1 : column[id];
        const auto user = source != nullptr ? *source : id;
        auto& place = row[id] = source != nullptr ? row[*source] : 0;
        // Blocks next to each other look connected, so only a source may be on the left and only a target on the right
        const auto looksConnected = [&](int candidate)
        {
            const auto right = grid.userAt(candidate, column[id] + 1);
            const auto& next = targets[id];
            return !grid.isFree(candidate, first - 1, first - 1, user) ||
                   (!right.empty() && std::find(next.begin(), next.end(), right) == next.end());
        };
        while (!grid.isFree(place, column[id], column[id], id) || !grid.isFree(place, first, column[id] - 1, user) ||
               looksConnected(place))
            ++place;
        grid.occupy(place, first, column[id] - 1, user);
        grid.occupy(place, column[id], column[id], id);

        // Keep the way to the next block free
        auto end = layout.columns;
        for (const auto& target : targets[id])
            end = std::min(end, column[target]);
        if (!targets[id].empty() && grid.isFree(place, column[id] + 1, end - 1, id))
            grid.occupy(place, column[id] + 1, end - 1, id);
        layout.rows = std::max(layout.rows, place + 1);
    }

    for (const auto& connection : connections)
    {
        const auto &from = connection.from, &to = connection.to;
        Wire wire{connection, column[from], row[from], column[to], row[to], 0};
        const auto isFree = [&](int lane) { return grid.isFree(lane, wire.fromColumn + 1, wire.toColumn - 1, from); };
        const auto startsPath = targets[from].size() > 1 && sources[to].size() == 1;
        wire.lane = startsPath ? wire.toRow : wire.fromRow;
        if (!isFree(wire.lane))
            wire.lane = startsPath ? wire.fromRow : wire.toRow;
        if (!isFree(wire.lane))
            for (wire.lane = std::max(wire.fromRow, wire.toRow) + 1; !isFree(wire.lane);)
                ++wire.lane;
        grid.occupy(wire.lane, wire.fromColumn + 1, wire.toColumn - 1, from);
        layout.rows = std::max(layout.rows, wire.lane + 1);
        layout.wires.push_back(std::move(wire));
    }

    const auto isMuted = [&](const std::string& id)
    { return std::find(mutedNodes.begin(), mutedNodes.end(), id) != mutedNodes.end(); };
    audible.insert(AudioGraph::kMainOutput);
    for (auto id = order.rbegin(); id != order.rend(); ++id)
    {
        const auto& next = targets[*id];
        if (std::any_of(next.begin(), next.end(), [&](const auto& target) { return audible.contains(target); }))
            audible.insert(*id);
        if (isMuted(*id))
            audible.erase(*id);
    }
    for (const auto& id : order)
        layout.blocks.push_back({id, column[id], row[id], audible.contains(id)});
    return layout;
}

const RoutingLayout::Block* RoutingLayout::find(std::string_view id) const noexcept
{
    const auto found = std::find_if(blocks.begin(), blocks.end(), [id](const Block& block) { return block.id == id; });
    return found == blocks.end() ? nullptr : &*found;
}

#include "gtr/graph/AudioGraph.h"

#include <algorithm>
#include <set>
#include <utility>

namespace gtr
{

std::string AudioGraph::outputId(int bus)
{
    return bus == 0 ? std::string(kMainOutput) : "output.aux" + std::to_string(bus);
}

int AudioGraph::outputBus(std::string_view id) noexcept
{
    if (id == kMainOutput)
        return 0;
    constexpr std::string_view prefix = "output.aux";
    if (id.size() == prefix.size() + 1 && id.substr(0, prefix.size()) == prefix)
        if (const auto bus = id.back() - '0'; bus >= 1 && bus < kNumOutputBuses)
            return bus;
    return -1;
}

GraphNode& AudioGraph::addNode(std::string id, std::string type, std::string label)
{
    return nodeList.emplace_back(GraphNode{std::move(id), std::move(type), std::move(label), false, {}});
}

bool AudioGraph::removeNode(std::string_view id)
{
    const auto removed = std::erase_if(nodeList, [id](const GraphNode& node) { return node.id == id; });
    std::erase_if(connectionList, [id](const GraphConnection& c) { return c.from == id || c.to == id; });
    return removed > 0;
}

GraphNode* AudioGraph::find(std::string_view id) noexcept
{
    const auto found = std::find_if(nodeList.begin(), nodeList.end(), [id](const auto& node) { return node.id == id; });
    return found == nodeList.end() ? nullptr : &*found;
}

const GraphNode* AudioGraph::find(std::string_view id) const noexcept
{
    const auto found = std::find_if(nodeList.begin(), nodeList.end(), [id](const auto& node) { return node.id == id; });
    return found == nodeList.end() ? nullptr : &*found;
}

void AudioGraph::connect(std::string from, std::string to)
{
    connectionList.push_back({std::move(from), std::move(to)});
}

bool AudioGraph::disconnect(std::string_view from, std::string_view to)
{
    return std::erase_if(connectionList, [&](const GraphConnection& c) { return c.from == from && c.to == to; }) > 0;
}

void AudioGraph::connectChain(const std::vector<std::string>& ids)
{
    for (size_t i = 1; i < ids.size(); ++i)
        connect(ids[i - 1], ids[i]);
}

bool AudioGraph::insertBetween(std::string_view from, std::string_view to, const std::string& node)
{
    for (auto& connection : connectionList)
        if (connection.from == from && connection.to == to)
        {
            auto target = std::exchange(connection.to, node);
            connect(node, std::move(target));
            return true;
        }
    return false;
}

Status AudioGraph::validate(const ModuleRegistry& registry) const
{
    std::set<std::string_view> ids;
    for (const auto& node : nodeList)
    {
        if (node.id.empty() || node.id.find('/') != std::string::npos || node.id == kInput || outputBus(node.id) >= 0 ||
            node.id == "tuner")
            return Status::failure("\"" + node.id + "\" cannot be the id of a node");
        if (!ids.insert(node.id).second)
            return Status::failure("The id \"" + node.id + "\" is used twice");
        if (registry.find(node.type) == nullptr)
            return Status::failure("There is no module of the type \"" + node.type + "\"");
    }

    for (size_t i = 0; i < connectionList.size(); ++i)
    {
        const auto& connection = connectionList[i];
        if (connection.from != kInput && !ids.contains(connection.from))
            return Status::failure("A connection starts at \"" + connection.from + "\", which does not exist");
        if (outputBus(connection.to) < 0 && !ids.contains(connection.to))
            return Status::failure("A connection ends at \"" + connection.to + "\", which does not exist");
        if (std::find(connectionList.begin(), connectionList.begin() + std::ptrdiff_t(i), connection) !=
            connectionList.begin() + std::ptrdiff_t(i))
            return Status::failure("\"" + connection.from + "\" and \"" + connection.to + "\" are connected twice");
    }

    if (processingOrder().size() != nodeList.size())
        return Status::failure("The connections form a loop");
    return Status::success();
}

std::vector<int> AudioGraph::processingOrder() const
{
    // Kahn's algorithm. Among the nodes that are ready the first in the list wins, so the order is reproducible
    std::vector<int> order;
    std::vector<bool> done(nodeList.size(), false);
    for (bool progress = true; progress;)
    {
        progress = false;
        for (size_t i = 0; i < nodeList.size(); ++i)
        {
            if (done[i])
                continue;
            const auto waiting = std::any_of(connectionList.begin(), connectionList.end(),
                                             [&](const GraphConnection& c)
                                             {
                                                 if (c.to != nodeList[i].id)
                                                     return false;
                                                 for (size_t j = 0; j < nodeList.size(); ++j)
                                                     if (nodeList[j].id == c.from)
                                                         return !done[j];
                                                 return false;
                                             });
            if (!waiting)
            {
                done[i] = progress = true;
                order.push_back(int(i));
                break;
            }
        }
    }
    return order;
}

} // namespace gtr

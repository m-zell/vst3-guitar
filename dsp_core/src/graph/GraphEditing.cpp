#include "gtr/graph/GraphEditing.h"

#include "gtr/state/Preset.h"

#include <algorithm>
#include <set>

namespace gtr::editing
{

namespace
{

using Ids = std::vector<std::string>;

const AudioGraph& defaultRig()
{
    static const auto graph = makeDefaultPreset().graph;
    return graph;
}

bool isSend(const GraphConnection& connection)
{
    return AudioGraph::outputBus(connection.to) > 0;
}

Ids sourcesOf(const AudioGraph& graph, std::string_view id)
{
    Ids result;
    for (const auto& connection : graph.connections())
        if (connection.to == id)
            result.push_back(connection.from);
    return result;
}

/** Without sends. */
Ids targetsOf(const AudioGraph& graph, std::string_view id)
{
    Ids result;
    for (const auto& connection : graph.connections())
        if (connection.from == id && !isSend(connection))
            result.push_back(connection.to);
    return result;
}

bool isConnected(const AudioGraph& graph, const GraphConnection& connection)
{
    const auto& all = graph.connections();
    return std::find(all.begin(), all.end(), connection) != all.end();
}

/** Whether there is a way that does not touch the node `without`. */
bool reachesWithout(const AudioGraph& graph, std::string_view from, std::string_view to, std::string_view without)
{
    std::set<std::string_view> seen{from};
    std::vector<std::string_view> open{from};
    while (!open.empty())
    {
        const auto current = open.back();
        open.pop_back();
        if (current == to)
            return true;
        for (const auto& connection : graph.connections())
            if (connection.from == current && connection.to != without && seen.insert(connection.to).second)
                open.push_back(connection.to);
    }
    return false;
}

/** Cuts a node out of the signal flow and closes the gap. New connections take the place of the old ones in the list,
    because the order of the list is the order in which the paths are shown. */
void closeGap(AudioGraph& graph, std::string_view id, bool keepSends)
{
    const auto before = graph;
    std::vector<GraphConnection> result;
    const auto add = [&result](const GraphConnection& connection)
    {
        if (std::find(result.begin(), result.end(), connection) == result.end())
            result.push_back(connection);
    };
    for (const auto& connection : before.connections())
    {
        if (connection.from == id)
        {
            if (keepSends && isSend(connection))
                add(connection);
            continue;
        }
        if (connection.to != id)
        {
            add(connection);
            continue;
        }
        for (const auto& next : before.connections())
            if (next.from == id && !(keepSends && isSend(next)) && !reachesWithout(before, connection.from, next.to, id))
                add({connection.from, next.to});
    }
    graph.connections() = std::move(result);
}

bool labelIsTaken(const AudioGraph& graph, const std::string& label, const ModuleInfo& type)
{
    return std::any_of(graph.nodes().begin(), graph.nodes().end(), [&](const GraphNode& node)
                       { return node.label == label || (node.label.empty() && node.type == type.typeId && type.name == label); });
}

/** "Chorus", "Chorus 2", "Chorus 3" ... */
std::string freeLabel(const AudioGraph& graph, const std::string& wanted, const ModuleInfo& type)
{
    auto label = wanted;
    for (int number = 2; labelIsTaken(graph, label, type); ++number)
        label = wanted + " " + std::to_string(number);
    return label;
}

/** Whether everything around a path stays connected without it. */
bool isBesideOthers(const AudioGraph& graph, const Ids& path)
{
    const auto sources = sourcesOf(graph, path.front()), targets = targetsOf(graph, path.back());
    return !sources.empty() && !targets.empty() &&
           std::all_of(sources.begin(), sources.end(), [&](const auto& id) { return targetsOf(graph, id).size() > 1; }) &&
           std::all_of(targets.begin(), targets.end(), [&](const auto& id) { return sourcesOf(graph, id).size() > 1; });
}

/** One module between several sources and targets. */
void connectBetween(AudioGraph& graph, const Ids& sources, const std::string& first, const std::string& last, const Ids& targets)
{
    for (const auto& source : sources)
        graph.connect(source, first);
    for (const auto& target : targets)
        graph.connect(last, target);
}

} // namespace

std::string addModule(AudioGraph& graph, const ModuleInfo& type)
{
    for (const auto& node : defaultRig().nodes())
        if (node.type == type.typeId && graph.find(node.id) == nullptr)
        {
            const auto label = freeLabel(graph, node.label.empty() ? type.name : node.label, type);
            graph.addNode(node.id, type.typeId, label == type.name ? "" : label);
            return node.id;
        }

    const auto base = type.typeId.substr(type.typeId.rfind('.') + 1);
    // Ids of the default rig belong to a certain type and stay free for it
    const auto isTaken = [&](const std::string& id)
    { return id.empty() || id == "tuner" || id == AudioGraph::kInput || graph.find(id) || defaultRig().find(id); };
    auto id = base;
    for (int number = 2; isTaken(id); ++number)
        id = base + "_" + std::to_string(number);
    const auto label = freeLabel(graph, type.name, type);
    graph.addNode(id, type.typeId, label == type.name ? "" : label);
    return id;
}

std::string insertInto(AudioGraph& graph, const GraphConnection& connection, const ModuleInfo& type)
{
    if (!isConnected(graph, connection))
        return {};
    const auto id = addModule(graph, type);
    graph.insertBetween(connection.from, connection.to, id);
    return id;
}

std::string insertBefore(AudioGraph& graph, std::string_view target, const ModuleInfo& type)
{
    if (graph.find(target) == nullptr && target != AudioGraph::kMainOutput)
        return {};
    const std::string targetId(target);
    const auto id = addModule(graph, type);
    for (auto& connection : graph.connections())
        if (connection.to == targetId)
            connection.to = id;
    graph.connect(id, targetId);
    return id;
}

std::string insertAfter(AudioGraph& graph, std::string_view source, const ModuleInfo& type)
{
    if (graph.find(source) == nullptr && source != AudioGraph::kInput)
        return {};
    const std::string sourceId(source);
    const auto id = addModule(graph, type);
    for (auto& connection : graph.connections())
        if (connection.from == sourceId && !isSend(connection))
            connection.from = id;
    graph.connect(sourceId, id);
    return id;
}

std::string replace(AudioGraph& graph, const ModuleRegistry& registry, std::string_view id, const ModuleInfo& type)
{
    const auto* old = graph.find(id);
    if (old == nullptr)
        return {};
    const std::string oldId(id);
    const auto label = old->label;
    const auto* oldType = registry.find(old->type);
    const auto describesOldModule = oldType != nullptr && label.starts_with(oldType->name); // for example "Chorus 2"
    const auto bypassed = old->bypassed;
    const auto connections = graph.connections();
    graph.removeNode(oldId);

    const auto newId = addModule(graph, type);
    auto* node = graph.find(newId);
    node->bypassed = bypassed;
    // "Amp A" and the like stay together with the host parameters of that name
    const auto* standard = defaultRig().find(oldId);
    const auto isHostName = standard != nullptr && standard->label == label && defaultRig().find(newId) != nullptr;
    if (!label.empty() && !describesOldModule && !isHostName && !labelIsTaken(graph, label, type))
        node->label = label;
    graph.connections() = connections;
    for (auto& connection : graph.connections())
    {
        if (connection.from == oldId)
            connection.from = newId;
        if (connection.to == oldId)
            connection.to = newId;
    }
    return newId;
}

std::string completeAmp(AudioGraph& graph, const ModuleRegistry& registry, const std::string& preamp)
{
    const auto* node = graph.find(preamp);
    const auto* type = node != nullptr ? registry.find(node->type) : nullptr;
    const auto* power = type != nullptr ? registry.find(type->powerAmp) : nullptr;
    if (power != nullptr)
        (void)insertAfter(graph, preamp, *power);
    return node != nullptr ? preamp : std::string();
}

std::string powerAmpOf(const AudioGraph& graph, const ModuleRegistry& registry, std::string_view preamp)
{
    std::set<std::string> seen;
    std::vector<std::string> open{std::string(preamp)};
    for (size_t i = 0; i < open.size(); ++i) // breadth first, so the nearest one wins
        for (const auto& target : targetsOf(graph, open[i]))
        {
            const auto* node = graph.find(target);
            const auto* type = node != nullptr ? registry.find(node->type) : nullptr;
            if (type == nullptr || !seen.insert(target).second)
                continue;
            if (type->category == ModuleCategory::PowerAmp)
                return target;
            if (type->category != ModuleCategory::Cabinet && type->category != ModuleCategory::Preamp)
                open.push_back(target);
        }
    return {};
}

std::vector<std::string> effectsLoopOf(const AudioGraph& graph, const ModuleRegistry& registry, std::string_view preamp)
{
    Ids result;
    const auto power = powerAmpOf(graph, registry, preamp);
    if (!power.empty())
        for (const auto& node : graph.nodes())
            if (node.id != preamp && node.id != power && reaches(graph, preamp, node.id) && reaches(graph, node.id, power))
                result.push_back(node.id);
    return result;
}

std::string loopAround(const AudioGraph& graph, const ModuleRegistry& registry, const GraphConnection& connection)
{
    for (const auto& node : graph.nodes())
    {
        const auto* type = registry.find(node.type);
        if (type == nullptr || type->category != ModuleCategory::Preamp)
            continue;
        const auto power = powerAmpOf(graph, registry, node.id);
        if (!power.empty() && reaches(graph, node.id, connection.from) && reaches(graph, connection.to, power))
            return node.id;
    }
    return {};
}

std::string replaceAmp(AudioGraph& graph, const ModuleRegistry& registry, std::string_view preamp, const ModuleInfo& type)
{
    const auto oldPower = powerAmpOf(graph, registry, preamp);
    const auto id = replace(graph, registry, preamp, type);
    const auto* power = registry.find(type.powerAmp);
    if (!id.empty() && !oldPower.empty() && power != nullptr)
        (void)replace(graph, registry, oldPower, *power);
    return id;
}

bool isBehindCabinet(const AudioGraph& graph, const ModuleRegistry& registry, std::string_view id)
{
    return std::any_of(graph.nodes().begin(), graph.nodes().end(),
                       [&](const GraphNode& node)
                       {
                           const auto* type = registry.find(node.type);
                           return node.id != id && type != nullptr && type->category == ModuleCategory::Cabinet &&
                                  reaches(graph, node.id, id);
                       });
}

bool remove(AudioGraph& graph, std::string_view id)
{
    const std::string nodeId(id);
    if (graph.find(nodeId) == nullptr)
        return false;
    // Without the last module of a path nothing is left of it, so its sends must not move to the module in front of it
    const auto sources = sourcesOf(graph, nodeId), targets = targetsOf(graph, nodeId);
    const auto isWholePath =
        !targets.empty() && std::all_of(sources.begin(), sources.end(),
                                        [&](const auto& source)
                                        {
                                            return std::all_of(targets.begin(), targets.end(), [&](const auto& target)
                                                               { return reachesWithout(graph, source, target, nodeId); });
                                        });
    if (!isWholePath)
        closeGap(graph, nodeId, false);
    return graph.removeNode(nodeId);
}

bool moveInto(AudioGraph& graph, std::string_view id, const GraphConnection& connection)
{
    const std::string nodeId(id);
    const auto target = connection; // may be part of the list that changes now
    if (graph.find(nodeId) == nullptr || target.from == nodeId || target.to == nodeId || !isConnected(graph, target))
        return false;
    closeGap(graph, nodeId, true);
    return graph.insertBetween(target.from, target.to, nodeId);
}

bool reaches(const AudioGraph& graph, std::string_view from, std::string_view to)
{
    return reachesWithout(graph, from, to, {});
}

bool canAddPath(const AudioGraph& graph, std::string_view from, std::string_view to)
{
    const auto isSource = from == AudioGraph::kInput || graph.find(from) != nullptr;
    const auto isTarget = to == AudioGraph::kMainOutput || graph.find(to) != nullptr;
    return isSource && isTarget && !reaches(graph, to, from);
}

std::string addPath(AudioGraph& graph, const ModuleRegistry& registry, const std::string& from, const std::string& to)
{
    const auto* strip = registry.find(kPathType);
    if (strip == nullptr || !canAddPath(graph, from, to))
        return {};
    const auto id = addModule(graph, *strip);
    graph.connectChain({from, id, to});
    return id;
}

std::string splitBefore(AudioGraph& graph, const ModuleRegistry& registry, std::string_view id, const std::string& to)
{
    const auto* strip = registry.find(kPathType);
    const auto sources = sourcesOf(graph, id);
    if (strip == nullptr || sources.empty() ||
        !std::all_of(sources.begin(), sources.end(), [&](const auto& source) { return canAddPath(graph, source, to); }))
        return {};
    const auto added = addModule(graph, *strip);
    connectBetween(graph, sources, added, added, {to});
    return added;
}

std::vector<std::string> joinsFor(const AudioGraph& graph, std::string_view id)
{
    Ids open, joins;
    for (const auto& node : graph.nodes())
        if (reaches(graph, id, node.id))
            open.push_back(node.id);
    while (!open.empty())
    {
        // There is always one that no other can still lead to, because the graph has no loops
        const auto next =
            std::find_if(open.begin(), open.end(),
                         [&](const auto& candidate)
                         {
                             return std::none_of(open.begin(), open.end(), [&](const auto& other)
                                                 { return other != candidate && reaches(graph, other, candidate); });
                         });
        if (next == open.end())
            break;
        joins.push_back(*next);
        open.erase(next);
    }
    joins.emplace_back(AudioGraph::kMainOutput);
    return joins;
}

std::vector<std::string> pathOf(const AudioGraph& graph, std::string_view id)
{
    Ids path{std::string(id)};
    const auto isNode = [&graph](const std::string& other) { return graph.find(other) != nullptr; };
    for (;;)
    {
        const auto sources = sourcesOf(graph, path.front());
        if (sources.size() != 1 || !isNode(sources[0]) || targetsOf(graph, sources[0]).size() != 1)
            break;
        path.insert(path.begin(), sources[0]);
    }
    for (;;)
    {
        const auto targets = targetsOf(graph, path.back());
        if (targets.size() != 1 || !isNode(targets[0]) || sourcesOf(graph, targets[0]).size() != 1)
            break;
        path.push_back(targets[0]);
    }

    return isBesideOthers(graph, path) ? path : Ids{std::string(id)};
}

bool isInParallelPath(const AudioGraph& graph, std::string_view id)
{
    return isBesideOthers(graph, pathOf(graph, id));
}

std::string duplicatePath(AudioGraph& graph, const ModuleRegistry& registry, std::string_view id)
{
    const auto* strip = registry.find(kPathType);
    if (strip == nullptr || graph.find(id) == nullptr)
        return {};
    const auto path = pathOf(graph, id);
    const auto sources = sourcesOf(graph, path.front()), targets = targetsOf(graph, path.back());
    if (sources.empty() || targets.empty())
        return {};

    for (const auto& original : path)
        if (registry.find(graph.find(original)->type) == nullptr)
            return {};

    Ids copies;
    bool hasStrip = false;
    for (const auto& original : path)
    {
        const auto node = *graph.find(original);
        copies.push_back(addModule(graph, *registry.find(node.type)));
        auto* copy = graph.find(copies.back());
        copy->bypassed = node.bypassed;
        copy->state = node.state;
        hasStrip = hasStrip || node.type == kPathType;
    }
    if (!hasStrip) // otherwise the balance between original and copy could not be changed
        copies.push_back(addModule(graph, *strip));
    graph.connectChain(copies);
    connectBetween(graph, sources, copies.front(), copies.back(), targets);
    return copies.front();
}

bool removePath(AudioGraph& graph, std::string_view id)
{
    if (graph.find(id) == nullptr || !isInParallelPath(graph, id))
        return false;
    for (const auto& node : pathOf(graph, id))
        graph.removeNode(node);
    return true;
}

bool canDisconnect(const AudioGraph& graph, const GraphConnection& connection)
{
    return isConnected(graph, connection) && targetsOf(graph, connection.from).size() > 1 &&
           sourcesOf(graph, connection.to).size() > 1;
}

void toggleSend(AudioGraph& graph, const std::string& from, int bus)
{
    if (bus < 1 || bus >= kNumOutputBuses)
        return;
    if (!graph.disconnect(from, AudioGraph::outputId(bus)))
        graph.connect(from, AudioGraph::outputId(bus));
}

} // namespace gtr::editing

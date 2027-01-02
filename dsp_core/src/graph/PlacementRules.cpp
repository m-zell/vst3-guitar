#include "gtr/graph/PlacementRules.h"

#include "gtr/graph/GraphEditing.h"

#include <algorithm>
#include <functional>
#include <set>

namespace gtr::placement
{

namespace
{

using enum ModuleCategory;

class Inspector
{
public:
    Inspector(const AudioGraph& graphToInspect, const ModuleRegistry& moduleRegistry)
        : graph(graphToInspect), registry(moduleRegistry)
    {
    }

    void inspect(const GraphNode& node, std::vector<Problem>& problems) const
    {
        const auto* type = typeOf(node.id);
        if (type == nullptr)
            return;
        const auto report = [&](Rule rule) { problems.push_back({node.id, rule}); };
        const auto everywhere = [](ModuleCategory) { return true; };

        switch (type->category)
        {
            case Preamp:
            case Amplifier:
                if (finds(
                        node.id, false, [](auto c) { return c == Preamp || c == Amplifier || c == PowerAmp || c == Cabinet; },
                        everywhere))
                    report(Rule::PreampTooLate);
                else if (type->category == Preamp && !finds(node.id, true, [](auto c) { return c == PowerAmp; }, everywhere))
                    report(Rule::PreampWithoutPowerAmp);
                break;
            case PowerAmp:
                if (finds(node.id, false, [](auto c) { return c == Amplifier || c == PowerAmp || c == Cabinet; }, everywhere))
                    report(Rule::PowerAmpTooLate);
                break;
            case Cabinet:
                if (finds(node.id, false, [](auto c) { return c == Cabinet; }, everywhere))
                    report(Rule::CabinetBehindCabinet);
                else if (hearsInputDirectly(node.id))
                    report(Rule::CabinetWithoutPowerAmp);
                break;
            case Effect:
            {
                const auto passes = [](auto c) { return c == Effect || c == Utility; };
                const auto isBehindAmp = finds(node.id, false, [](auto c) { return c == Amplifier || c == PowerAmp; }, passes);
                const auto leadsToCabinet = finds(node.id, true, [](auto c) { return c == Cabinet; }, passes);
                if (isBehindAmp && leadsToCabinet)
                    report(Rule::EffectAtSpeakerLevel);
                break;
            }
            case Utility: break;
        }
    }

private:
    using Test = std::function<bool(ModuleCategory)>;

    [[nodiscard]] const ModuleInfo* typeOf(std::string_view id) const
    {
        const auto* node = graph.find(id);
        return node != nullptr ? registry.find(node->type) : nullptr;
    }

    /** Whether there is a module in one direction that is `wanted`. The search goes on behind modules that it `passes`. */
    [[nodiscard]] bool finds(const std::string& start, bool forwards, const Test& wanted, const Test& passes) const
    {
        std::set<std::string> seen{start};
        std::vector<std::string> open{start};
        for (size_t i = 0; i < open.size(); ++i)
            for (const auto& connection : graph.connections())
            {
                if ((forwards ? connection.from : connection.to) != open[i])
                    continue;
                const auto next = forwards ? connection.to : connection.from;
                const auto* type = typeOf(next);
                if (type == nullptr || !seen.insert(next).second)
                    continue;
                if (wanted(type->category))
                    return true;
                if (passes(type->category))
                    open.push_back(next);
            }
        return false;
    }

    /** Whether there is a way from the input that does not lead through a power amp. */
    [[nodiscard]] bool hearsInputDirectly(const std::string& id) const
    {
        std::set<std::string> seen{id};
        std::vector<std::string> open{id};
        for (size_t i = 0; i < open.size(); ++i)
            for (const auto& connection : graph.connections())
            {
                if (connection.to != open[i])
                    continue;
                if (connection.from == AudioGraph::kInput)
                    return true;
                const auto* type = typeOf(connection.from);
                if (type != nullptr && type->category != PowerAmp && type->category != Amplifier &&
                    seen.insert(connection.from).second)
                    open.push_back(connection.from);
            }
        return false;
    }

    const AudioGraph& graph;
    const ModuleRegistry& registry;
};

bool isPowerAmp(const ModuleInfo* type)
{
    return type != nullptr && (type->category == PowerAmp || type->category == Amplifier);
}

bool hasPowerAmp(const AudioGraph& graph, const ModuleRegistry& registry)
{
    return std::any_of(graph.nodes().begin(), graph.nodes().end(),
                       [&](const GraphNode& node) { return isPowerAmp(registry.find(node.type)); });
}

} // namespace

std::vector<Problem> problemsOf(const AudioGraph& graph, const ModuleRegistry& registry)
{
    const Inspector inspector(graph, registry);
    std::vector<Problem> problems;
    for (const auto& node : graph.nodes())
        inspector.inspect(node, problems);
    return problems;
}

bool isAllowed(const AudioGraph& before, const AudioGraph& after, const ModuleRegistry& registry, std::string_view placed)
{
    if (hasPowerAmp(before, registry) && !hasPowerAmp(after, registry))
        return false;
    auto known = problemsOf(before, registry);
    for (const auto& problem : problemsOf(after, registry))
    {
        if (problem.node == placed)
            return false;
        // A module that replaced another one takes over its problem
        const auto isNew = before.find(problem.node) == nullptr;
        const auto old = std::find_if(known.begin(), known.end(),
                                      [&](const Problem& candidate) {
                                          return candidate.rule == problem.rule &&
                                                 (isNew ? after.find(candidate.node) == nullptr : candidate.node == problem.node);
                                      });
        if (old == known.end())
            return false;
        known.erase(old);
    }
    return true;
}

bool canRemove(const AudioGraph& graph, const ModuleRegistry& registry, std::string_view id)
{
    const auto* node = graph.find(id);
    if (node == nullptr)
        return false;
    if (isPowerAmp(registry.find(node->type)))
    {
        const auto problems = problemsOf(graph, registry);
        if (std::none_of(problems.begin(), problems.end(), [id](const Problem& problem) { return problem.node == id; }))
            return false;
    }
    auto without = graph;
    return editing::remove(without, id) && isAllowed(graph, without, registry);
}

} // namespace gtr::placement

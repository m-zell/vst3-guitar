#include "gtr/graph/PlacementRules.h"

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
        const auto report = [&](Rule rule, const std::string& text)
        { problems.push_back({node.id, rule, nameOf(node.id) + text}); };
        const auto everywhere = [](ModuleCategory) { return true; };

        switch (type->category)
        {
            case Preamp:
            case Amplifier:
                if (const auto other = nearest(
                        node.id, false, [](auto c) { return c == Preamp || c == Amplifier || c == PowerAmp || c == Cabinet; },
                        everywhere);
                    !other.empty())
                    report(Rule::PreampTooLate, " cannot be behind " + nameOf(other));
                break;
            case PowerAmp:
                if (const auto other = nearest(
                        node.id, false, [](auto c) { return c == Amplifier || c == PowerAmp || c == Cabinet; }, everywhere);
                    !other.empty())
                    report(Rule::PowerAmpTooLate, " cannot be behind " + nameOf(other));
                break;
            case Cabinet:
                if (const auto other = nearest(node.id, false, [](auto c) { return c == Cabinet; }, everywhere); !other.empty())
                    report(Rule::CabinetBehindCabinet, " cannot be behind " + nameOf(other));
                else if (hearsInputDirectly(node.id))
                    report(Rule::CabinetWithoutPowerAmp, " needs a power amp in front of it");
                break;
            case Effect:
            {
                const auto passes = [](auto c) { return c == Effect || c == Utility; };
                const auto amp = nearest(node.id, false, [](auto c) { return c == Amplifier || c == PowerAmp; }, passes);
                const auto cabinet = nearest(node.id, true, [](auto c) { return c == Cabinet; }, passes);
                if (!amp.empty() && !cabinet.empty())
                    report(Rule::EffectAtSpeakerLevel, " cannot be between " + nameOf(amp) + " and " + nameOf(cabinet));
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

    [[nodiscard]] std::string nameOf(std::string_view id) const
    {
        const auto* node = graph.find(id);
        return node->label.empty() ? typeOf(id)->name : node->label;
    }

    /** The closest module in one direction that is `wanted`. The search goes on behind modules that it `passes`. */
    [[nodiscard]] std::string nearest(const std::string& start, bool forwards, const Test& wanted, const Test& passes) const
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
                    return next;
                if (passes(type->category))
                    open.push_back(next);
            }
        return {};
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

} // namespace

std::vector<Problem> problemsOf(const AudioGraph& graph, const ModuleRegistry& registry)
{
    const Inspector inspector(graph, registry);
    std::vector<Problem> problems;
    for (const auto& node : graph.nodes())
        inspector.inspect(node, problems);
    return problems;
}

Status checkChange(const AudioGraph& before, const AudioGraph& after, const ModuleRegistry& registry, std::string_view placed)
{
    auto known = problemsOf(before, registry);
    const auto problems = problemsOf(after, registry);
    // What is wrong with the module in the hand of the user explains more than what it would do to the others
    for (const auto& problem : problems)
        if (problem.node == placed)
            return Status::failure(problem.text);
    for (const auto& problem : problems)
    {
        // A module that replaced another one takes over its problem
        const auto isNew = before.find(problem.node) == nullptr;
        const auto old = std::find_if(known.begin(), known.end(),
                                      [&](const Problem& candidate) {
                                          return candidate.rule == problem.rule &&
                                                 (isNew ? after.find(candidate.node) == nullptr : candidate.node == problem.node);
                                      });
        if (old == known.end())
            return Status::failure(problem.text);
        known.erase(old);
    }
    return Status::success();
}

const char* summaryFor(ModuleCategory category) noexcept
{
    switch (category)
    {
        case Amplifier:
        case Preamp: return "only one in a path, before power amp and cabinet";
        case PowerAmp: return "only one in a path, behind the preamp, before the cabinet";
        case Cabinet: return "only directly behind a power amp";
        case Effect: return "not between power amp and cabinet";
        case Utility: break;
    }
    return "";
}

} // namespace gtr::placement

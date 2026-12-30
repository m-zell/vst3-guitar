#pragma once

#include "gtr/core/IAudioModule.h"
#include "gtr/core/ModuleRegistry.h"
#include "gtr/core/Status.h"

#include <string>
#include <string_view>
#include <vector>

namespace gtr
{

/** The main bus and four auxiliary ones, all stereo. */
inline constexpr int kNumOutputBuses = 5;

/** One module in the graph. */
struct GraphNode
{
    std::string id;    ///< Unique in the graph and stable, because automation and presets refer to it.
    std::string type;  ///< Type id in the ModuleRegistry.
    std::string label; ///< Shown to the user. Empty means the name of the module type.
    bool bypassed = false;
    ModuleState state;
};

struct GraphConnection
{
    std::string from; ///< A node, or AudioGraph::kInput.
    std::string to;   ///< A node, or an output such as AudioGraph::kMainOutput.

    bool operator==(const GraphConnection&) const = default;
};

/**
    Describes which modules exist and how the signal flows. This is plain data for the main thread, which presets
    store and editors change. Engine::setGraph() turns it into something that can play.

    Splitting and summing need no special nodes: a node with several outgoing connections feeds parallel paths and a
    node or output with several incoming ones receives their sum. A "utility.path" module at the end of a path sets
    its level, pan and polarity.
*/
class AudioGraph
{
public:
    static constexpr const char* kInput = "input";
    static constexpr const char* kMainOutput = "output.main";

    /** Index 0 is the main bus. The others are called "output.aux1" to "output.aux4". */
    static std::string outputId(int bus);
    /** Returns -1 if the id is not an output. */
    static int outputBus(std::string_view id) noexcept;

    /** Returns the new node, so that its state can be filled in. The reference is valid until the next change. */
    GraphNode& addNode(std::string id, std::string type, std::string label = {});
    /** Also removes the connections of the node. Returns false if it does not exist. */
    bool removeNode(std::string_view id);
    [[nodiscard]] GraphNode* find(std::string_view id) noexcept;
    [[nodiscard]] const GraphNode* find(std::string_view id) const noexcept;

    void connect(std::string from, std::string to);
    bool disconnect(std::string_view from, std::string_view to);
    /** Connects the ids one after the other, for example {"input", "drive", "amp", "output.main"}. */
    void connectChain(const std::vector<std::string>& ids);
    /** Puts a node into an existing connection. Returns false if there is no such connection. */
    bool insertBetween(std::string_view from, std::string_view to, const std::string& node);

    [[nodiscard]] const std::vector<GraphNode>& nodes() const noexcept { return nodeList; }
    [[nodiscard]] std::vector<GraphNode>& nodes() noexcept { return nodeList; }
    [[nodiscard]] const std::vector<GraphConnection>& connections() const noexcept { return connectionList; }
    [[nodiscard]] std::vector<GraphConnection>& connections() noexcept { return connectionList; }

    /** Checks ids, module types and connections, and that there is no feedback loop. */
    [[nodiscard]] Status validate(const ModuleRegistry& registry) const;

    /** Indices of nodes() in an order in which every node comes after its sources. Shorter than nodes() if the graph
        contains a loop. */
    [[nodiscard]] std::vector<int> processingOrder() const;

private:
    std::vector<GraphNode> nodeList;
    std::vector<GraphConnection> connectionList;
};

} // namespace gtr

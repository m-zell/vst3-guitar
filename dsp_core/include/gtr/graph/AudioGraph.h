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
    std::string id;        ///< Unique in the graph and stable, because automation and presets refer to it.
    std::string type;      ///< Type id in the ModuleRegistry.
    std::string label;     ///< Shown to the user. Empty means the name of the module type.
    bool bypassed = false; ///< Whether the signal passes the module unchanged.
    ModuleState state;     ///< Parameters and properties.
};

/** Leads the signal from one place to another. */
struct GraphConnection
{
    std::string from; ///< A node, or AudioGraph::kInput.
    std::string to;   ///< A node, or an output such as AudioGraph::kMainOutput.

    /** Compares both ends.
        @return True if both are the same. */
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
    static constexpr const char* kInput = "input";            ///< Source of the whole graph, the guitar behind the input level.
    static constexpr const char* kMainOutput = "output.main"; ///< The bus that the host plays.

    /** The id of an output for connections.
        @param bus 0 is the main bus. The others are called "output.aux1" to "output.aux4".
        @return Such as kMainOutput. */
    static std::string outputId(int bus);
    /** The opposite of outputId().
        @param id Any end of a connection.
        @return The number of the bus, or -1 if the id is not an output. */
    static int outputBus(std::string_view id) noexcept;

    /** Adds a module without connections.
        @param id    Must be new in this graph, see validate().
        @param type  ModuleInfo::typeId.
        @param label Empty for the name of the module type.
        @return The new node, so that its state can be filled in. Valid until the next change. */
    GraphNode& addNode(std::string id, std::string type, std::string label = {});
    /** Removes a module and its connections. editing::remove() also closes the gap.
        @param id GraphNode::id.
        @return False if there is no such node. */
    bool removeNode(std::string_view id);
    /** Looks up a node.
        @param id GraphNode::id.
        @return nullptr if there is no such node. Valid until the next change. */
    [[nodiscard]] GraphNode* find(std::string_view id) noexcept;
    /** Looks up a node for reading.
        @param id GraphNode::id.
        @return nullptr if there is no such node. Valid until the next change. */
    [[nodiscard]] const GraphNode* find(std::string_view id) const noexcept;

    /** Adds a connection without checking it, see validate().
        @param from A node or kInput.
        @param to   A node or an output. */
    void connect(std::string from, std::string to);
    /** Removes a connection.
        @param from Its source.
        @param to   Its target.
        @return False if there is no such connection. */
    bool disconnect(std::string_view from, std::string_view to);
    /** Connects places one after the other.
        @param ids For example {"input", "drive", "amp", "output.main"}. */
    void connectChain(const std::vector<std::string>& ids);
    /** Puts a node into an existing connection.
        @param from Source of the connection.
        @param to   Target of the connection.
        @param node Id of a node that is already in the graph.
        @return False if there is no such connection. */
    bool insertBetween(std::string_view from, std::string_view to, const std::string& node);

    /** All modules. Their order has no influence on the sound.
        @return In the order in which they were added. */
    [[nodiscard]] const std::vector<GraphNode>& nodes() const noexcept { return nodeList; }
    /** All modules, for changes of their settings.
        @return In the order in which they were added. */
    [[nodiscard]] std::vector<GraphNode>& nodes() noexcept { return nodeList; }
    /** All connections. Their order is the order in which the editor shows parallel paths.
        @return In the order in which they were added. */
    [[nodiscard]] const std::vector<GraphConnection>& connections() const noexcept { return connectionList; }
    /** All connections, for changes.
        @return In the order in which they were added. */
    [[nodiscard]] std::vector<GraphConnection>& connections() noexcept { return connectionList; }

    /** Checks ids, module types and connections, and that there is no feedback loop.
        @param registry Knows the possible types.
        @return The first problem, as a sentence for the user. */
    [[nodiscard]] Status validate(const ModuleRegistry& registry) const;

    /** Sorts the nodes so that every one comes after its sources.
        @return Indices of nodes(). Fewer than there are nodes if the graph contains a loop. */
    [[nodiscard]] std::vector<int> processingOrder() const;

private:
    std::vector<GraphNode> nodeList;
    std::vector<GraphConnection> connectionList;
};

} // namespace gtr

#pragma once

#include "gtr/graph/AudioGraph.h"

#include <string>
#include <vector>

/**
    Arranges a graph on a grid for the editor: the signal flows from left to right, parallel paths lie below each other.

    The positions follow from the connections alone, so nothing has to be stored and every preset looks tidy. This file
    knows nothing about iPlug2 and is covered by the tests of the core.
*/
struct RoutingLayout
{
    /** A module, the input or the main output on the grid. */
    struct Block
    {
        std::string id;      ///< A node, the input or the main output.
        int column = 0;      ///< From left to right, in the order of the signal.
        int row = 0;         ///< From top to bottom.
        bool audible = true; ///< False if everything behind it is muted or not connected.
    };

    /** Leaves the first block, runs along the row `lane` and enters the second one. */
    struct Wire
    {
        gtr::GraphConnection connection; ///< The connection that it shows.
        int fromColumn = 0;              ///< Block::column of the source.
        int fromRow = 0;                 ///< Block::row of the source.
        int toColumn = 0;                ///< Block::column of the target.
        int toRow = 0;                   ///< Block::row of the target.
        int lane = 0;                    ///< Row between both columns in which no block is in the way.
    };

    /** Calculates the positions.
        @param graph      The routing.
        @param mutedNodes Ids of modules that let nothing through. Only influences Block::audible.
        @return The same graph always gives the same layout. */
    static RoutingLayout of(const gtr::AudioGraph& graph, const std::vector<std::string>& mutedNodes = {});

    /** Looks up a block.
        @param id GraphNode::id, AudioGraph::kInput or AudioGraph::kMainOutput.
        @return nullptr if there is none. */
    [[nodiscard]] const Block* find(std::string_view id) const noexcept;

    std::vector<Block> blocks; ///< All modules, the input and the main output.
    std::vector<Wire> wires;   ///< Without the connections to auxiliary outputs, which the editor shows as labels.
    int columns = 0;           ///< Width of the grid.
    int rows = 0;              ///< Height of the grid.
};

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
    struct Block
    {
        std::string id; ///< A node, the input or the main output.
        int column = 0;
        int row = 0;
        bool audible = true; ///< False if everything behind it is muted or not connected.
    };

    /** Leaves the first block, runs along the row `lane` and enters the second one. */
    struct Wire
    {
        gtr::GraphConnection connection;
        int fromColumn = 0, fromRow = 0;
        int toColumn = 0, toRow = 0;
        int lane = 0;
    };

    /** `mutedNodes` only influences Block::audible. */
    static RoutingLayout of(const gtr::AudioGraph& graph, const std::vector<std::string>& mutedNodes = {});

    [[nodiscard]] const Block* find(std::string_view id) const noexcept;

    std::vector<Block> blocks;
    std::vector<Wire> wires; ///< Without the connections to auxiliary outputs, which the editor shows as labels.
    int columns = 0;
    int rows = 0;
};

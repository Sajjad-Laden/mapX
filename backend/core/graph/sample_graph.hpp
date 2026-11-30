// Small SYNTHETIC test network (8x8 grid with a "river", two bridges, one-way streets).
// It is generated in code, is flagged meta.synthetic = true, and does NOT follow real roads.
// Node id of grid cell (col i, row j) is j * kSampleCols + i.
#pragma once
#include "graph/graph.hpp"

namespace mapx {

inline constexpr int kSampleCols = 8;
inline constexpr int kSampleRows = 8;
inline NodeId sample_node(int col, int row) { return static_cast<NodeId>(row * kSampleCols + col); }

// Includes an isolated 2-node island and a one-way dead-end (used to test the SCC filter).
Graph build_sample_graph_raw();
// What the server loads when no real graph file exists: raw graph filtered to its largest SCC.
Graph build_sample_graph();

}  // namespace mapx

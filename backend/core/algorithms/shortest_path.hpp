// Shortest-path algorithms implemented from scratch (no routing libraries):
//   Dijkstra (binary heap), A* (haversine heuristic), Bellman-Ford.
// All of them work on a per-edge weight vector indexed by EdgeId, so the same code
// serves distance routing, time routing and traffic-aware routing.
#pragma once
#include <limits>
#include <vector>

#include "graph/graph.hpp"

namespace mapx {

using Weights = std::vector<double>;
inline constexpr double kInf = std::numeric_limits<double>::infinity();

struct SearchStats {
  std::uint64_t nodes_expanded = 0;   // vertices settled (Dijkstra/A*) or vertex scans (Bellman-Ford)
  std::uint64_t relaxations = 0;      // edge relaxation attempts
  std::uint64_t heap_pushes = 0;
  std::uint64_t peak_heap = 0;
  std::uint32_t passes = 0;           // Bellman-Ford only
  double runtime_ms = 0;
  std::size_t working_bytes = 0;      // size of the algorithm's own data structures
  bool timed_out = false;
  bool negative_cycle = false;
};

struct PathResult {
  bool found = false;
  double cost = kInf;
  std::vector<NodeId> nodes;  // src ... dst
  std::vector<EdgeId> edges;  // nodes.size() - 1 edges
  SearchStats stats;
};

// Dijkstra: requires non-negative weights. O((V + E) log V) with a binary heap.
PathResult dijkstra(const Graph& g, const Weights& w, NodeId src, NodeId dst);

// Distances from src to every node (no early stop). Used by tests and tools.
std::vector<double> dijkstra_all(const Graph& g, const Weights& w, NodeId src);

// Lower bound of (cost / meter) over all edges: the scale that turns a straight-line
// distance into an admissible AND consistent cost estimate. 1.0 for distance weights,
// 1 / v_max (s/m) for travel-time weights.
double min_cost_per_meter(const Graph& g, const Weights& w);

// A*: f(n) = g(n) + h(n), h(n) = haversine(n, goal) * cost_per_meter.
PathResult astar(const Graph& g, const Weights& w, NodeId src, NodeId dst, double cost_per_meter);

// Bellman-Ford: O(V E) worst case, supports negative weights (reports negative cycles).
// max_runtime_ms > 0 stops the search after that time (result.stats.timed_out).
PathResult bellman_ford(const Graph& g, const Weights& w, NodeId src, NodeId dst,
                        double max_runtime_ms = 0);

}  // namespace mapx

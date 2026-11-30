#include <cmath>
#include <vector>

#include "algorithms/shortest_path.hpp"
#include "graph/sample_graph.hpp"
#include "generate_graphs.hpp"
#include "testing.hpp"
#include "traffic/traffic.hpp"

using namespace mapx;

namespace {

// 0->1 (4), 0->2 (1), 2->1 (2), 1->3 (1), 2->3 (5), 3->4 (3); node 5 is isolated.
struct Diamond {
  Graph g;
  Weights w;
  Diamond() {
    for (int i = 0; i < 6; ++i) g.add_node({23.78 + i * 0.01, 90.4});
    const struct { NodeId a, b; double c; } es[] = {{0, 1, 4}, {0, 2, 1}, {2, 1, 2}, {1, 3, 1}, {2, 3, 5}, {3, 4, 3}};
    for (const auto& e : es) { g.add_edge(e.a, e.b, e.c, 30, RoadType::Residential); w.push_back(e.c); }
  }
};

void check_path_is_valid(const Graph& g, const Weights& w, const PathResult& r, NodeId s, NodeId t) {
  CHECK(r.found);
  CHECK_EQ(r.nodes.front(), s);
  CHECK_EQ(r.nodes.back(), t);
  CHECK_EQ(r.nodes.size(), r.edges.size() + 1);
  double sum = 0;
  for (std::size_t i = 0; i < r.edges.size(); ++i) {
    CHECK_EQ(g.edge_from(r.edges[i]), r.nodes[i]);
    CHECK_EQ(g.edge(r.edges[i]).to, r.nodes[i + 1]);
    sum += w[r.edges[i]];
  }
  CHECK_NEAR(sum, r.cost, 1e-6 * std::max(1.0, r.cost));
}

}  // namespace

TEST(dijkstra_finds_known_shortest_path) {
  Diamond d;
  const auto r = dijkstra(d.g, d.w, 0, 3);
  CHECK(r.found);
  CHECK_NEAR(r.cost, 4.0, 1e-9);
  CHECK_EQ(r.nodes.size(), 4u);  // 0 -> 2 -> 1 -> 3
  CHECK_EQ(r.nodes[1], 2u);
  CHECK_EQ(r.nodes[2], 1u);
  check_path_is_valid(d.g, d.w, r, 0, 3);
  CHECK_NEAR(dijkstra(d.g, d.w, 0, 4).cost, 7.0, 1e-9);
}

TEST(all_algorithms_agree_on_diamond) {
  Diamond d;
  const auto a = dijkstra(d.g, d.w, 0, 4), b = astar(d.g, d.w, 0, 4, 0.0), c = bellman_ford(d.g, d.w, 0, 4);
  CHECK_NEAR(a.cost, b.cost, 1e-9);
  CHECK_NEAR(a.cost, c.cost, 1e-9);
  CHECK(a.nodes == b.nodes && a.nodes == c.nodes);
}

TEST(unreachable_and_invalid_queries) {
  Diamond d;
  CHECK(!dijkstra(d.g, d.w, 4, 0).found);   // 4 has no outgoing edges (one-way graph)
  CHECK(!dijkstra(d.g, d.w, 0, 5).found);   // isolated node
  CHECK(!astar(d.g, d.w, 0, 5, 0.0).found);
  CHECK(!bellman_ford(d.g, d.w, 0, 5).found);
  CHECK(!dijkstra(d.g, d.w, 0, 99).found);  // invalid id
  CHECK(!dijkstra(d.g, d.w, 99, 0).found);
}

TEST(source_equals_destination) {
  Diamond d;
  const auto r = dijkstra(d.g, d.w, 2, 2);
  CHECK(r.found);
  CHECK_NEAR(r.cost, 0.0, 1e-12);
  CHECK_EQ(r.nodes.size(), 1u);
  CHECK(r.edges.empty());
}

TEST(dijkstra_all_matches_single_target) {
  Diamond d;
  const auto dist = dijkstra_all(d.g, d.w, 0);
  for (NodeId t = 0; t < 5; ++t) CHECK_NEAR(dist[t], dijkstra(d.g, d.w, 0, t).cost, 1e-9);
  CHECK(std::isinf(dist[5]));
}

TEST(bellman_ford_handles_negative_edges_without_cycles) {
  Graph g;
  for (int i = 0; i < 4; ++i) g.add_node({23.78, 90.4 + i * 0.01});
  Weights w;
  const struct { NodeId a, b; double c; } es[] = {{0, 1, 4}, {0, 2, 5}, {2, 1, -3}, {1, 3, 2}};
  for (const auto& e : es) { g.add_edge(e.a, e.b, 100, 30, RoadType::Residential); w.push_back(e.c); }
  const auto r = bellman_ford(g, w, 0, 3);
  CHECK(r.found);
  CHECK_NEAR(r.cost, 4.0, 1e-9);  // 0 -> 2 -> 1 -> 3 = 5 - 3 + 2
}

TEST(bellman_ford_detects_negative_cycle) {
  Graph g;
  for (int i = 0; i < 4; ++i) g.add_node({23.78, 90.4 + i * 0.01});
  Weights w;
  const struct { NodeId a, b; double c; } es[] = {{0, 1, 1}, {1, 2, -2}, {2, 1, 1}, {2, 3, 1}};
  for (const auto& e : es) { g.add_edge(e.a, e.b, 100, 30, RoadType::Residential); w.push_back(e.c); }
  const auto r = bellman_ford(g, w, 0, 3);
  CHECK(r.stats.negative_cycle);
  CHECK(!r.found);
}

TEST(algorithms_agree_on_all_graph_families_distance_and_time) {
  const GraphFamily fams[] = {GraphFamily::Random, GraphFamily::Grid, GraphFamily::RoadLike};
  for (GraphFamily fam : fams) {
    for (std::uint64_t seed = 1; seed <= 3; ++seed) {
      const Graph g = generate_graph(fam, 300, seed);
      CHECK(g.num_nodes() > 100);
      const Weights wd = distance_weights(g), wt = time_weights(g, nullptr);
      const double sd = min_cost_per_meter(g, wd), st = min_cost_per_meter(g, wt);
      Rng rng(seed * 77 + 5);
      for (int q = 0; q < 25; ++q) {
        const NodeId s = rng.below(static_cast<std::uint32_t>(g.num_nodes()));
        const NodeId t = rng.below(static_cast<std::uint32_t>(g.num_nodes()));
        const auto d1 = dijkstra(g, wd, s, t), a1 = astar(g, wd, s, t, sd), b1 = bellman_ford(g, wd, s, t);
        const auto d2 = dijkstra(g, wt, s, t), a2 = astar(g, wt, s, t, st), b2 = bellman_ford(g, wt, s, t);
        CHECK(d1.found && a1.found && b1.found && d2.found && a2.found && b2.found);
        CHECK_NEAR(d1.cost, a1.cost, 1e-6 * std::max(1.0, d1.cost));
        CHECK_NEAR(d1.cost, b1.cost, 1e-6 * std::max(1.0, d1.cost));
        CHECK_NEAR(d2.cost, a2.cost, 1e-6 * std::max(1.0, d2.cost));
        CHECK_NEAR(d2.cost, b2.cost, 1e-6 * std::max(1.0, d2.cost));
        check_path_is_valid(g, wd, a1, s, t);
        check_path_is_valid(g, wt, a2, s, t);
      }
    }
  }
}

TEST(astar_expands_no_more_than_dijkstra_on_grid) {
  const Graph g = generate_graph(GraphFamily::Grid, 1600, 4);
  const Weights w = distance_weights(g);
  const double scale = min_cost_per_meter(g, w);
  std::uint64_t dj = 0, as = 0;
  Rng rng(9);
  for (int q = 0; q < 20; ++q) {
    const NodeId s = rng.below(static_cast<std::uint32_t>(g.num_nodes()));
    const NodeId t = rng.below(static_cast<std::uint32_t>(g.num_nodes()));
    dj += dijkstra(g, w, s, t).stats.nodes_expanded;
    as += astar(g, w, s, t, scale).stats.nodes_expanded;
  }
  CHECK(as < dj);  // the heuristic must help on a geometric grid
}

TEST(one_way_streets_are_respected_on_sample_graph) {
  const Graph g = build_sample_graph();
  const Weights w = distance_weights(g);
  // Column 1 is one-way northbound (row j -> j+1).
  const auto up = dijkstra(g, w, sample_node(1, 0), sample_node(1, 1));
  const auto down = dijkstra(g, w, sample_node(1, 1), sample_node(1, 0));
  CHECK(up.found && down.found);
  CHECK_EQ(up.edges.size(), 1u);
  CHECK(down.edges.size() > 1u);  // must detour around the one-way street
  CHECK(down.cost > up.cost);
}

TEST(disconnected_and_dead_end_nodes_in_raw_sample_graph) {
  const Graph g = build_sample_graph_raw();
  const Weights w = distance_weights(g);
  const NodeId island = static_cast<NodeId>(kSampleCols * kSampleRows);       // island node A
  const NodeId dead_end = static_cast<NodeId>(kSampleCols * kSampleRows + 2); // one-way dead end
  CHECK(!dijkstra(g, w, sample_node(0, 0), island).found);
  CHECK(dijkstra(g, w, sample_node(7, 7), dead_end).found);   // can get in ...
  CHECK(!dijkstra(g, w, dead_end, sample_node(0, 0)).found);  // ... but not out
}

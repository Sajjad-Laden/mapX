#include <cstdio>

#include "graph/graph.hpp"
#include "graph/graph_io.hpp"
#include "graph/sample_graph.hpp"
#include "testing.hpp"

using namespace mapx;

namespace {
// 0 -> 1 -> 2 -> 0 is a cycle, 2 -> 3 is a one-way exit to a dead end, 4 <-> 5 is an island.
Graph tiny() {
  Graph g;
  for (int i = 0; i < 6; ++i) g.add_node({23.78 + i * 0.001, 90.40});
  g.add_edge(0, 1, 100, 30, RoadType::Residential);
  g.add_edge(1, 2, 100, 30, RoadType::Residential);
  g.add_edge(2, 0, 100, 30, RoadType::Residential);
  g.add_edge(2, 3, 100, 30, RoadType::Residential);
  g.add_edge(4, 5, 100, 30, RoadType::Residential);
  g.add_edge(5, 4, 100, 30, RoadType::Residential);
  return g;
}
}  // namespace

TEST(graph_adjacency_and_edge_lookup) {
  Graph g = tiny();
  CHECK_EQ(g.num_nodes(), 6u);
  CHECK_EQ(g.num_edges(), 6u);
  CHECK_EQ(g.out_edges(2).size(), 2u);
  for (EdgeId e = 0; e < g.num_edges(); ++e) CHECK_EQ(g.edge(e).id, e);
  CHECK_EQ(g.edge_from(3), 2u);
  CHECK_EQ(g.edge(3).to, 3u);
}

TEST(graph_one_way_edges_are_directed) {
  Graph g = tiny();
  bool back = false;
  for (const auto& e : g.out_edges(3)) back = back || e.to == 2;
  CHECK(!back);  // 2 -> 3 exists but 3 -> 2 does not
  CHECK(g.out_edges(3).empty());
}

TEST(graph_geometry_reverses_for_opposite_direction) {
  Graph g;
  const NodeId a = g.add_node({23.78, 90.40}), b = g.add_node({23.79, 90.41});
  const auto geom = g.add_geometry({{23.78, 90.40}, {23.785, 90.41}, {23.79, 90.41}});
  g.add_edge(a, b, 1000, 30, RoadType::Residential, geom, false);
  g.add_edge(b, a, 1000, 30, RoadType::Residential, geom, true);
  const auto fwd = g.edge_geometry(0), bwd = g.edge_geometry(1);
  CHECK_EQ(fwd.size(), 3u);
  CHECK_NEAR(fwd.front().lat, 23.78, 1e-12);
  CHECK_NEAR(bwd.front().lat, 23.79, 1e-12);
  CHECK_NEAR(bwd.back().lat, 23.78, 1e-12);
}

TEST(scc_counts_components) {
  Graph g = tiny();
  int n = 0;
  const auto comp = strongly_connected_components(g, &n);
  CHECK_EQ(n, 3);  // {0,1,2}, {3}, {4,5}
  CHECK(comp[0] == comp[1] && comp[1] == comp[2]);
  CHECK(comp[4] == comp[5] && comp[3] != comp[0] && comp[4] != comp[0]);
}

TEST(scc_filter_keeps_largest_component) {
  Graph g = tiny();
  auto r = keep_largest_scc(g);
  CHECK_EQ(r.graph.num_nodes(), 3u);
  CHECK_EQ(r.nodes_removed, 3u);
  CHECK_EQ(r.graph.num_edges(), 3u);
  CHECK_EQ(r.edges_removed, 3u);
  CHECK(r.old_to_new[3] == kNoNode && r.old_to_new[4] == kNoNode);
}

TEST(sample_graph_raw_has_island_and_dead_end_and_filtered_does_not) {
  const Graph raw = build_sample_graph_raw();
  const Graph clean = build_sample_graph();
  CHECK_EQ(raw.num_nodes(), 64u + 3u);
  CHECK_EQ(clean.num_nodes(), 64u);
  CHECK(clean.meta.synthetic);
}

TEST(graph_file_round_trip) {
  const Graph g = build_sample_graph();
  const std::string path = "mapx_roundtrip_test.mxg";
  save_graph(g, path);
  const Graph h = load_graph(path);
  std::remove(path.c_str());
  CHECK_EQ(h.num_nodes(), g.num_nodes());
  CHECK_EQ(h.num_edges(), g.num_edges());
  CHECK_EQ(h.places.size(), g.places.size());
  CHECK(h.meta.synthetic == g.meta.synthetic);
  for (EdgeId e = 0; e < g.num_edges(); ++e) {
    CHECK_EQ(h.edge_from(e), g.edge_from(e));
    CHECK_EQ(h.edge(e).to, g.edge(e).to);
    CHECK_NEAR(h.edge(e).length_m, g.edge(e).length_m, 1e-2);
    CHECK_EQ(h.edge_name(e), g.edge_name(e));
    CHECK_EQ(h.edge_geometry(e).size(), g.edge_geometry(e).size());
  }
}

TEST(graph_load_rejects_garbage) {
  const std::string path = "mapx_garbage_test.mxg";
  FILE* f = std::fopen(path.c_str(), "wb");
  std::fputs("not a graph\n", f);
  std::fclose(f);
  bool threw = false;
  try { load_graph(path); } catch (const std::runtime_error&) { threw = true; }
  std::remove(path.c_str());
  CHECK(threw);
}

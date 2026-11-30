#include <cmath>

#include "importer/graph_builder.hpp"
#include "testing.hpp"

using namespace mapx;

namespace {

void node(OsmData& d, std::int64_t id, double lat, double lon, Tags tags = {}) {
  d.nodes[id] = OsmNode{id, lat, lon, std::move(tags)};
}
void way(OsmData& d, std::int64_t id, std::vector<std::int64_t> nodes, Tags tags) {
  d.ways.push_back(OsmWay{id, std::move(nodes), std::move(tags)});
}

// Hand-made fixture (coordinates are fictional test data, not real roads).
//   Main St (two-way) : 1-2-3-4-5 along a line;   Cross St (one-way): 3-6-7;   a footway 5-8
OsmData crossing() {
  OsmData d;
  for (int i = 1; i <= 5; ++i) node(d, i, 23.7800 + i * 0.0005, 90.4000);
  node(d, 6, 23.7815, 90.4005);
  node(d, 7, 23.7815, 90.4010);
  node(d, 8, 23.7830, 90.4000);
  way(d, 100, {1, 2, 3, 4, 5}, {{"highway", "residential"}, {"name", "Main St"}});
  way(d, 101, {3, 6, 7}, {{"highway", "residential"}, {"name", "Cross St"}, {"oneway", "yes"}});
  way(d, 102, {5, 8}, {{"highway", "footway"}});
  return d;
}

ImportOptions raw_options() {
  ImportOptions o;
  o.keep_largest_scc = false;
  return o;
}

}  // namespace

TEST(importer_only_real_intersections_become_vertices) {
  const auto r = build_graph(crossing(), raw_options());
  // vertices: way ends 1, 5, 7 and the shared node 3; nodes 2, 4, 6 are shape points only
  CHECK_EQ(r.report.vertices, 4u);
  CHECK_EQ(r.graph.num_nodes(), 4u);
  // Main St split in two segments (x2 directions) + Cross St one-way (x1)
  CHECK_EQ(r.graph.num_edges(), 5u);
  CHECK_EQ(r.report.skipped_not_drivable, 1u);  // the footway
  CHECK_EQ(r.report.oneway_ways, 1u);
}

TEST(importer_keeps_shape_points_and_measures_real_length) {
  const OsmData d = crossing();
  const auto r = build_graph(d, raw_options());
  bool found = false;
  for (EdgeId e = 0; e < r.graph.num_edges(); ++e) {
    if (r.graph.edge_name(e) != "Main St") continue;
    if (r.graph.osm_id(r.graph.edge_from(e)) != 1) continue;
    found = true;
    const auto geo = r.graph.edge_geometry(e);
    CHECK_EQ(geo.size(), 3u);  // 1 -> 2 -> 3
    CHECK_NEAR(r.graph.edge(e).length_m,
               haversine_m({23.7805, 90.4}, {23.7810, 90.4}) + haversine_m({23.7810, 90.4}, {23.7815, 90.4}), 0.5);
  }
  CHECK(found);
}

TEST(importer_respects_oneway_forward_and_reverse) {
  OsmData d;
  node(d, 1, 23.78, 90.40); node(d, 2, 23.79, 90.40); node(d, 3, 23.80, 90.40);
  way(d, 1, {1, 2}, {{"highway", "primary"}, {"oneway", "-1"}});
  way(d, 2, {2, 3}, {{"highway", "primary"}, {"oneway", "yes"}});
  const auto r = build_graph(d, raw_options());
  CHECK_EQ(r.graph.num_edges(), 2u);
  for (EdgeId e = 0; e < r.graph.num_edges(); ++e) {
    const auto from = r.graph.osm_id(r.graph.edge_from(e)), to = r.graph.osm_id(r.graph.edge(e).to);
    if (from == 2 && to == 1) continue;  // oneway=-1 runs against the way direction
    CHECK(from == 2 && to == 3);
  }
}

TEST(importer_roundabout_is_one_way_and_motorway_defaults_to_one_way) {
  OsmData d;
  node(d, 1, 23.7800, 90.4000); node(d, 2, 23.7800, 90.4010); node(d, 3, 23.7810, 90.4005);
  node(d, 11, 23.7790, 90.3990); node(d, 12, 23.7790, 90.4020); node(d, 13, 23.7820, 90.4005);
  way(d, 1, {1, 2, 3, 1}, {{"highway", "tertiary"}, {"junction", "roundabout"}});
  way(d, 2, {1, 11}, {{"highway", "tertiary"}});
  way(d, 3, {2, 12}, {{"highway", "tertiary"}});
  way(d, 4, {3, 13}, {{"highway", "tertiary"}});
  const auto r = build_graph(d, raw_options());
  CHECK_EQ(r.graph.num_nodes(), 6u);
  CHECK_EQ(r.graph.num_edges(), 3u + 3u * 2u);  // ring one-way (3) + three two-way spokes
  const auto sccs = build_graph(d, ImportOptions{}).graph;
  CHECK_EQ(sccs.num_nodes(), 6u);  // ring + spokes form one strongly connected component

  OsmData m;
  node(m, 1, 23.78, 90.40); node(m, 2, 23.79, 90.40);
  way(m, 1, {1, 2}, {{"highway", "motorway"}});
  way(m, 2, {1, 2}, {{"highway", "motorway"}, {"oneway", "no"}});
  CHECK_EQ(build_graph(m, raw_options()).graph.num_edges(), 3u);  // 1 (implicit one-way) + 2 (explicit two-way)
}

TEST(importer_speed_rules) {
  CHECK_NEAR(parse_maxspeed_kph("50"), 50.0, 1e-9);
  CHECK_NEAR(parse_maxspeed_kph("30 mph"), 48.28032, 1e-3);
  CHECK_NEAR(parse_maxspeed_kph("40;60"), 40.0, 1e-9);
  CHECK(parse_maxspeed_kph("signals") < 0);
  CHECK(parse_maxspeed_kph("none") < 0);
  OsmData d;
  node(d, 1, 23.78, 90.40); node(d, 2, 23.79, 90.40); node(d, 3, 23.80, 90.40);
  way(d, 1, {1, 2}, {{"highway", "residential"}, {"maxspeed", "50"}});
  way(d, 2, {2, 3}, {{"highway", "residential"}});
  ImportOptions o = raw_options();
  o.speeds = KvConfig::parse("speed.residential=25\n");
  const auto r = build_graph(d, o);
  for (EdgeId e = 0; e < r.graph.num_edges(); ++e) {
    const bool tagged = r.graph.osm_id(r.graph.edge_from(e)) == 1 || r.graph.osm_id(r.graph.edge(e).to) == 1;
    CHECK_NEAR(r.graph.edge(e).base_speed_kph, tagged ? 50.0 : 25.0, 1e-3);
  }
}

TEST(importer_skips_unusable_ways) {
  OsmData d;
  for (int i = 1; i <= 8; ++i) node(d, i, 23.78 + i * 0.001, 90.40);
  way(d, 1, {1, 2}, {{"highway", "residential"}, {"access", "private"}});
  way(d, 2, {2, 3}, {{"highway", "residential"}, {"motor_vehicle", "no"}});
  way(d, 3, {3, 4}, {{"highway", "service"}, {"service", "parking_aisle"}});
  way(d, 4, {4, 5}, {{"highway", "residential"}, {"area", "yes"}});
  way(d, 5, {5, 99}, {{"highway", "residential"}});                        // node 99 is missing
  way(d, 6, {6, 7}, {{"highway", "residential"}, {"access", "no"}, {"motor_vehicle", "yes"}});  // allowed
  way(d, 7, {7, 8}, {{"highway", "cycleway"}});
  const auto r = build_graph(d, raw_options());
  CHECK_EQ(r.report.drivable_ways, 1u);
  CHECK_EQ(r.report.skipped_access, 2u);
  CHECK_EQ(r.report.skipped_missing_nodes, 1u);
  CHECK_EQ(r.graph.num_edges(), 2u);
}

TEST(importer_scc_filter_removes_dead_ends_and_islands) {
  OsmData d;
  node(d, 1, 23.780, 90.400); node(d, 2, 23.781, 90.400); node(d, 3, 23.781, 90.401); node(d, 4, 23.780, 90.401);
  node(d, 5, 23.790, 90.400);  // reachable only through a one-way street
  node(d, 6, 23.800, 90.400); node(d, 7, 23.801, 90.400);  // island
  way(d, 1, {1, 2, 3, 4, 1}, {{"highway", "residential"}});
  way(d, 2, {3, 5}, {{"highway", "residential"}, {"oneway", "yes"}});
  way(d, 3, {6, 7}, {{"highway", "residential"}});
  const auto r = build_graph(d, ImportOptions{});
  // Nodes 2 and 4 are only shape points of the loop, so the loop has two vertices (1 and 3)
  // joined by two segments (4 directed edges). Node 5 (dead end) and 6, 7 (island) are removed.
  CHECK_EQ(r.report.final_nodes, 2u);
  CHECK_EQ(r.report.final_edges, 4u);
  CHECK_EQ(r.report.nodes_removed_by_scc, 3u);
  CHECK_EQ(r.report.edges_removed_by_scc, 3u);
}

TEST(importer_names_and_places) {
  OsmData d;
  node(d, 1, 23.78, 90.40); node(d, 2, 23.79, 90.40);
  node(d, 3, 23.785, 90.405, {{"place", "suburb"}, {"name", "Test Suburb"}});
  node(d, 4, 23.786, 90.405, {{"amenity", "bench"}});  // no name => ignored
  way(d, 1, {1, 2}, {{"highway", "primary"}, {"name", "Bangla Name"}, {"name:en", "English Name"}});
  way(d, 2, {2, 1}, {{"highway", "primary"}, {"ref", "N1"}});
  const auto r = build_graph(d, raw_options());
  bool english = false, ref = false;
  for (EdgeId e = 0; e < r.graph.num_edges(); ++e) {
    english = english || r.graph.edge_name(e) == "English Name";
    ref = ref || r.graph.edge_name(e) == "N1";
  }
  CHECK(english && ref);
  CHECK_EQ(r.graph.places.size(), 1u);
  CHECK(r.graph.places[0].kind == "place:suburb");
  CHECK(r.graph.places[0].name == "Test Suburb");
}

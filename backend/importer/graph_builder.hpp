// Turns raw OSM nodes/ways into a MapX routing graph.
//  1. keep drivable highway ways (respecting access tags)
//  2. vertices = way endpoints and nodes shared by several way positions (true intersections);
//     all other nodes only provide road-shape geometry
//  3. split ways into segments between vertices, measure length along the real geometry
//  4. apply one-way rules, speeds (maxspeed tag or per-class defaults) and names
//  5. keep the largest strongly connected component
#pragma once
#include <string>

#include "graph/graph.hpp"
#include "importer/osm_model.hpp"
#include "utils/kv_config.hpp"

namespace mapx {

struct ImportOptions {
  KvConfig speeds;                  // keys: speed.<road_type> (km/h)
  bool prefer_english_names = true;
  bool keep_largest_scc = true;
};

struct ImportReport {
  std::size_t osm_nodes = 0, osm_ways = 0;
  std::size_t drivable_ways = 0, skipped_not_drivable = 0, skipped_access = 0, skipped_missing_nodes = 0;
  std::size_t oneway_ways = 0, skipped_self_loops = 0;
  std::size_t vertices = 0, edges_before_scc = 0;
  std::size_t nodes_removed_by_scc = 0, edges_removed_by_scc = 0;
  std::size_t final_nodes = 0, final_edges = 0, places = 0;
  std::string to_text() const;
};

struct BuildResult {
  Graph graph;
  ImportReport report;
};

BuildResult build_graph(const OsmData& osm, const ImportOptions& opt);

// Exposed for tests.
double parse_maxspeed_kph(const std::string& value);  // <= 0 when unusable

}  // namespace mapx

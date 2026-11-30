// Weighted directed road graph stored as an adjacency list.
// Topology and static attributes live here; traffic state is kept elsewhere
// (per-edge arrays indexed by EdgeId) so traffic updates never touch the topology.
#pragma once
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "geographic/geo.hpp"
#include "models/types.hpp"

namespace mapx {

struct Edge {
  NodeId to = kNoNode;
  EdgeId id = kNoEdge;
  double length_m = 0;
  float base_speed_kph = 20;
  RoadType road = RoadType::Residential;
  bool reversed = false;           // geometry is stored in the opposite direction
  std::uint32_t geom = kNoGeom;    // index into the shared geometry pool
  std::uint32_t name = 0;          // index into the name pool (0 = unnamed)
};

struct Place {
  std::string name;
  LatLon pos;
  std::string kind;
};

struct GraphMeta {
  bool synthetic = false;
  std::string source = "unknown";
  std::string data_date = "unknown";
  std::string description;
};

class Graph {
 public:
  Graph() { names_.push_back(""); name_ids_[""] = 0; }

  NodeId add_node(const LatLon& pos, std::int64_t osm_id = 0);
  std::uint32_t add_geometry(std::vector<LatLon> polyline);  // full polyline incl. both endpoints
  std::uint32_t intern_name(const std::string& name);
  EdgeId add_edge(NodeId from, NodeId to, double length_m, double speed_kph, RoadType road,
                  std::uint32_t geom = kNoGeom, bool reversed = false, std::uint32_t name = 0);

  std::size_t num_nodes() const { return pos_.size(); }
  std::size_t num_edges() const { return edge_index_.size(); }
  std::size_t num_geometries() const { return geoms_.size(); }
  std::size_t num_names() const { return names_.size(); }

  const LatLon& pos(NodeId n) const { return pos_[n]; }
  const std::vector<LatLon>& positions() const { return pos_; }
  std::int64_t osm_id(NodeId n) const { return osm_[n]; }
  const std::vector<Edge>& out_edges(NodeId n) const { return adj_[n]; }
  const Edge& edge(EdgeId e) const { return adj_[edge_index_[e].first][edge_index_[e].second]; }
  NodeId edge_from(EdgeId e) const { return edge_index_[e].first; }
  const std::string& name(std::uint32_t idx) const { return names_[idx]; }
  const std::string& edge_name(EdgeId e) const { return names_[edge(e).name]; }
  const std::vector<LatLon>& raw_geometry(std::uint32_t g) const { return geoms_[g]; }
  // Polyline of an edge in its travel direction (always >= 2 points).
  std::vector<LatLon> edge_geometry(EdgeId e) const;

  double max_speed_kph() const;
  BBox bbox() const;
  std::size_t approx_bytes() const;

  GraphMeta meta;
  std::vector<Place> places;

 private:
  std::vector<LatLon> pos_;
  std::vector<std::int64_t> osm_;
  std::vector<std::vector<Edge>> adj_;
  std::vector<std::pair<NodeId, std::uint32_t>> edge_index_;
  std::vector<std::vector<LatLon>> geoms_;
  std::vector<std::string> names_;
  std::unordered_map<std::string, std::uint32_t> name_ids_;
};

// Tarjan's algorithm (iterative). Returns the component index of every node.
std::vector<int> strongly_connected_components(const Graph& g, int* num_components = nullptr);

struct SccFilterResult {
  Graph graph;
  std::size_t nodes_removed = 0;
  std::size_t edges_removed = 0;
  std::vector<NodeId> old_to_new;  // kNoNode for removed nodes
};
// Keeps only the largest strongly connected component, so a route exists between any two nodes.
SccFilterResult keep_largest_scc(const Graph& g);

}  // namespace mapx

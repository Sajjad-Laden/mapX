#include "graph/sample_graph.hpp"

namespace mapx {

namespace {
constexpr double kLat0 = 23.7800, kLon0 = 90.4000;  // arbitrary anchor near central Dhaka
constexpr double kDLat = 0.0015, kDLon = 0.0016;

LatLon cell(int i, int j) { return {kLat0 + j * kDLat, kLon0 + i * kDLon}; }

double polyline_length(const std::vector<LatLon>& pts) {
  double s = 0;
  for (std::size_t k = 1; k < pts.size(); ++k) s += haversine_m(pts[k - 1], pts[k]);
  return s;
}

// Adds one road segment (two directed edges unless one_way) sharing one geometry.
void add_segment(Graph& g, NodeId a, NodeId b, double speed, RoadType road, const std::string& name,
                 bool one_way, double bend_lat = 0.0) {
  std::vector<LatLon> pts{g.pos(a)};
  if (bend_lat != 0.0) {
    const LatLon m{(g.pos(a).lat + g.pos(b).lat) / 2 + bend_lat, (g.pos(a).lon + g.pos(b).lon) / 2};
    pts.push_back(m);
  }
  pts.push_back(g.pos(b));
  const double len = polyline_length(pts);
  const auto geom = g.add_geometry(pts);
  const auto nm = g.intern_name(name);
  g.add_edge(a, b, len, speed, road, geom, false, nm);
  if (!one_way) g.add_edge(b, a, len, speed, road, geom, true, nm);
}
}  // namespace

Graph build_sample_graph_raw() {
  Graph g;
  g.meta.synthetic = true;
  g.meta.source = "synthetic test network (generated in code)";
  g.meta.data_date = "n/a";
  g.meta.description = "SYNTHETIC SAMPLE: these are not real roads. Import OpenStreetMap data for real routing.";
  for (int j = 0; j < kSampleRows; ++j)
    for (int i = 0; i < kSampleCols; ++i) g.add_node(cell(i, j));

  for (int j = 0; j < kSampleRows; ++j) {
    for (int i = 0; i + 1 < kSampleCols; ++i) {
      if (i == 3 && j != 2 && j != 5) continue;  // the "river" between column 3 and 4: bridges on rows 2 and 5
      if (j == 2) add_segment(g, sample_node(i, j), sample_node(i + 1, j), 35, RoadType::Secondary, "Sample East-West Avenue", false);
      else if (j == 5) add_segment(g, sample_node(i, j), sample_node(i + 1, j), 40, RoadType::Primary, "Sample Ring Road", false, 0.00004);
      else add_segment(g, sample_node(i, j), sample_node(i + 1, j), 20, RoadType::Residential, "Sample Lane H" + std::to_string(j), false);
    }
  }
  for (int i = 0; i < kSampleCols; ++i) {
    for (int j = 0; j + 1 < kSampleRows; ++j) {
      const NodeId lo = sample_node(i, j), hi = sample_node(i, j + 1);
      if (i == 3) add_segment(g, lo, hi, 40, RoadType::Primary, "Sample North-South Road", false);
      else if (i == 1) add_segment(g, lo, hi, 20, RoadType::Residential, "Sample One-way Street North", true);
      else if (i == 6) add_segment(g, hi, lo, 20, RoadType::Residential, "Sample One-way Street South", true);
      else add_segment(g, lo, hi, 20, RoadType::Residential, "Sample Lane V" + std::to_string(i), false);
    }
  }
  // Two-node island (unreachable from the grid) and a one-way dead end (reachable but no way out).
  const NodeId a = g.add_node({kLat0, kLon0 + 12 * kDLon});
  const NodeId b = g.add_node({kLat0 + kDLat, kLon0 + 12 * kDLon});
  add_segment(g, a, b, 20, RoadType::Residential, "Sample Island Road", false);
  const NodeId t = g.add_node({kLat0 + 7 * kDLat, kLon0 + 8 * kDLon});
  add_segment(g, sample_node(7, 7), t, 20, RoadType::Residential, "Sample Dead End", true);

  g.places = {
      {"Sample Place A (synthetic)", cell(0, 0), "place"},
      {"Sample Place B (synthetic)", cell(7, 0), "place"},
      {"Sample Place C (synthetic)", cell(0, 7), "place"},
      {"Sample Place D (synthetic)", cell(7, 7), "place"},
      {"Sample Bridge Market (synthetic)", cell(3, 5), "place"},
  };
  return g;
}

Graph build_sample_graph() { return keep_largest_scc(build_sample_graph_raw()).graph; }

}  // namespace mapx

#include "generate_graphs.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace mapx {

namespace {
constexpr double kLat0 = 23.78, kLon0 = 90.40, kMetersPerDegree = 111194.93;

LatLon at(double x_m, double y_m) {
  return {kLat0 + y_m / kMetersPerDegree, kLon0 + x_m / (kMetersPerDegree * std::cos(kLat0 * 3.14159265358979 / 180.0))};
}

void link(Graph& g, NodeId a, NodeId b, double factor, double speed, RoadType road, bool both) {
  const double len = haversine_m(g.pos(a), g.pos(b)) * factor;  // factor >= 1 keeps the heuristic valid
  g.add_edge(a, b, len, speed, road);
  if (both) g.add_edge(b, a, len, speed, road);
}

Graph make_random(int n, Rng& rng) {
  Graph g;
  const double side = 100.0 * std::sqrt(static_cast<double>(n));
  for (int i = 0; i < n; ++i) g.add_node(at(rng.uniform(0, side), rng.uniform(0, side)));
  std::vector<NodeId> perm(static_cast<std::size_t>(n));
  std::iota(perm.begin(), perm.end(), 0u);
  for (std::size_t i = perm.size(); i > 1; --i) std::swap(perm[i - 1], perm[rng.below(static_cast<std::uint32_t>(i))]);
  for (std::size_t i = 0; i < perm.size(); ++i)  // directed cycle => strongly connected
    link(g, perm[i], perm[(i + 1) % perm.size()], rng.uniform(1.0, 1.3), 30, RoadType::Residential, false);
  for (int i = 0; i < n; ++i)
    for (int k = 0; k < 3; ++k) {
      const NodeId j = rng.below(static_cast<std::uint32_t>(n));
      if (j != static_cast<NodeId>(i)) link(g, static_cast<NodeId>(i), j, rng.uniform(1.0, 1.3), 30, RoadType::Residential, false);
    }
  return g;
}

Graph make_grid(int n, Rng& rng) {
  Graph g;
  const int s = std::max(2, static_cast<int>(std::lround(std::sqrt(static_cast<double>(n)))));
  for (int y = 0; y < s; ++y)
    for (int x = 0; x < s; ++x) g.add_node(at(x * 100.0, y * 100.0));
  auto id = [&](int x, int y) { return static_cast<NodeId>(y * s + x); };
  for (int y = 0; y < s; ++y)
    for (int x = 0; x < s; ++x) {
      if (x + 1 < s) link(g, id(x, y), id(x + 1, y), rng.uniform(1.0, 1.15), 30, RoadType::Residential, true);
      if (y + 1 < s) link(g, id(x, y), id(x, y + 1), rng.uniform(1.0, 1.15), 30, RoadType::Residential, true);
    }
  return g;
}

Graph make_road_like(int n, Rng& rng) {
  Graph g;
  const int s = std::max(2, static_cast<int>(std::lround(std::sqrt(static_cast<double>(n)))));
  for (int y = 0; y < s; ++y)
    for (int x = 0; x < s; ++x) g.add_node(at(x * 100.0 + rng.uniform(-30, 30), y * 100.0 + rng.uniform(-30, 30)));
  auto id = [&](int x, int y) { return static_cast<NodeId>(y * s + x); };
  auto street = [&](int xa, int ya, int xb, int yb) {
    const bool arterial = (ya == yb && ya % 8 == 0) || (xa == xb && xa % 8 == 0);
    const double speed = arterial ? 40 : 20;
    const RoadType rt = arterial ? RoadType::Primary : RoadType::Residential;
    if (!arterial && rng.uniform() > 0.80) return;  // 20% of local streets are missing
    const bool one_way = !arterial && rng.uniform() < 0.15;
    NodeId a = id(xa, ya), b = id(xb, yb);
    if (one_way && rng.uniform() < 0.5) std::swap(a, b);
    link(g, a, b, rng.uniform(1.0, 1.15), speed, rt, !one_way);
  };
  for (int y = 0; y < s; ++y)
    for (int x = 0; x < s; ++x) {
      if (x + 1 < s) street(x, y, x + 1, y);
      if (y + 1 < s) street(x, y, x, y + 1);
      if (x + 1 < s && y + 1 < s && rng.uniform() < 0.05)  // occasional diagonal shortcut
        link(g, id(x, y), id(x + 1, y + 1), rng.uniform(1.0, 1.15), 20, RoadType::Residential, true);
    }
  return g;
}

}  // namespace

const char* to_string(GraphFamily f) {
  switch (f) {
    case GraphFamily::Random: return "random";
    case GraphFamily::Grid: return "grid";
    case GraphFamily::RoadLike: return "road_like";
  }
  return "random";
}

Graph generate_graph(GraphFamily family, int n_vertices, std::uint64_t seed) {
  Rng rng(seed);
  Graph g;
  switch (family) {
    case GraphFamily::Random: g = make_random(n_vertices, rng); break;
    case GraphFamily::Grid: g = make_grid(n_vertices, rng); break;
    case GraphFamily::RoadLike: g = make_road_like(n_vertices, rng); break;
  }
  g.meta.synthetic = true;
  g.meta.source = std::string("synthetic ") + to_string(family) + " graph";
  return keep_largest_scc(g).graph;
}

}  // namespace mapx

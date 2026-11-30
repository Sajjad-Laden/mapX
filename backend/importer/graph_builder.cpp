#include "importer/graph_builder.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <set>
#include <sstream>
#include <unordered_map>

namespace mapx {

namespace {

enum class Dir { Both, Forward, Backward };

std::string tag(const Tags& t, const char* key) {
  auto it = t.find(key);
  return it == t.end() ? std::string() : it->second;
}

bool is_one_of(const std::string& v, std::initializer_list<const char*> options) {
  for (const char* o : options)
    if (v == o) return true;
  return false;
}

// Returns false if the way is not usable by cars; counts the reason in the report.
bool drivable(const Tags& t, RoadType& rt, ImportReport& rep) {
  RoadType parsed;
  const std::string hw = tag(t, "highway");
  if (hw.empty() || !parse_road_type(hw, parsed)) { ++rep.skipped_not_drivable; return false; }
  if (parsed == RoadType::Service &&
      is_one_of(tag(t, "service"), {"parking_aisle", "driveway", "drive-through", "emergency_access"})) {
    ++rep.skipped_not_drivable;
    return false;
  }
  if (tag(t, "area") == "yes") { ++rep.skipped_not_drivable; return false; }
  const std::string access = tag(t, "access"), mv = tag(t, "motor_vehicle");
  const bool mv_allowed = is_one_of(mv, {"yes", "designated", "permissive"});
  if (is_one_of(mv, {"no", "private"}) || (is_one_of(access, {"no", "private"}) && !mv_allowed)) {
    ++rep.skipped_access;
    return false;
  }
  rt = parsed;
  return true;
}

Dir direction(const Tags& t, bool* explicit_oneway) {
  const std::string ow = tag(t, "oneway");
  *explicit_oneway = false;
  if (is_one_of(ow, {"yes", "true", "1"})) { *explicit_oneway = true; return Dir::Forward; }
  if (is_one_of(ow, {"-1", "reverse"})) { *explicit_oneway = true; return Dir::Backward; }
  if (is_one_of(ow, {"no", "false", "0"})) return Dir::Both;
  if (is_one_of(tag(t, "junction"), {"roundabout", "circular"})) { *explicit_oneway = true; return Dir::Forward; }
  if (is_one_of(tag(t, "highway"), {"motorway", "motorway_link"})) { *explicit_oneway = true; return Dir::Forward; }
  return Dir::Both;
}

std::string road_name(const Tags& t, bool prefer_english) {
  const std::string en = tag(t, "name:en"), nm = tag(t, "name"), ref = tag(t, "ref");
  if (prefer_english && !en.empty()) return en;
  if (!nm.empty()) return nm;
  if (!en.empty()) return en;
  return ref;
}

std::string place_kind(const Tags& t) {
  for (const char* key : {"place", "amenity", "tourism", "aeroway"}) {
    const std::string v = tag(t, key);
    if (!v.empty()) return std::string(key) + ":" + v;
  }
  if (tag(t, "railway") == "station") return "railway:station";
  return "";
}

}  // namespace

double parse_maxspeed_kph(const std::string& value) {
  const std::string first = value.substr(0, value.find(';'));
  const char* s = first.c_str();
  while (*s && std::isspace(static_cast<unsigned char>(*s))) ++s;
  char* end = nullptr;
  const double v = std::strtod(s, &end);
  if (end == s || v <= 0) return -1;
  const bool mph = first.find("mph") != std::string::npos;
  const double kph = mph ? v * 1.609344 : v;
  return std::min(140.0, std::max(5.0, kph));
}

std::string ImportReport::to_text() const {
  std::ostringstream o;
  o << "OSM nodes read:            " << osm_nodes << "\n"
    << "OSM ways read:             " << osm_ways << "\n"
    << "  drivable ways kept:      " << drivable_ways << " (" << oneway_ways << " one-way)\n"
    << "  skipped (not drivable):  " << skipped_not_drivable << "\n"
    << "  skipped (access tags):   " << skipped_access << "\n"
    << "  skipped (missing nodes): " << skipped_missing_nodes << "\n"
    << "intersection vertices:     " << vertices << "\n"
    << "directed edges built:      " << edges_before_scc << " (self-loops skipped: " << skipped_self_loops << ")\n"
    << "removed by SCC filter:     " << nodes_removed_by_scc << " nodes, " << edges_removed_by_scc << " edges\n"
    << "FINAL graph:               " << final_nodes << " nodes, " << final_edges << " directed edges\n"
    << "named places for search:   " << places << "\n";
  return o.str();
}

BuildResult build_graph(const OsmData& osm, const ImportOptions& opt) {
  BuildResult out;
  ImportReport& rep = out.report;
  rep.osm_nodes = osm.nodes.size();
  rep.osm_ways = osm.ways.size();

  // 1. choose drivable ways with complete geometry
  struct Usable { const OsmWay* way; RoadType road; };
  std::vector<Usable> usable;
  for (const auto& w : osm.ways) {
    RoadType rt = RoadType::Residential;
    if (!drivable(w.tags, rt, rep)) continue;
    bool complete = w.nodes.size() >= 2;
    for (auto id : w.nodes) complete = complete && osm.nodes.count(id) != 0;
    if (!complete) { ++rep.skipped_missing_nodes; continue; }
    usable.push_back({&w, rt});
  }
  rep.drivable_ways = usable.size();

  // 2. vertices: endpoints and nodes that appear at two or more way positions
  std::unordered_map<std::int64_t, int> refs;
  std::set<std::int64_t> endpoints;
  for (const auto& u : usable) {
    for (auto id : u.way->nodes) ++refs[id];
    endpoints.insert(u.way->nodes.front());
    endpoints.insert(u.way->nodes.back());
  }
  auto is_vertex = [&](std::int64_t id) { return refs[id] >= 2 || endpoints.count(id) != 0; };
  std::size_t vertex_count = 0;
  for (const auto& kv : refs) if (is_vertex(kv.first)) ++vertex_count;
  rep.vertices = vertex_count;

  Graph g;
  g.meta.synthetic = false;
  g.meta.source = "OpenStreetMap (c) OpenStreetMap contributors, ODbL";
  g.meta.data_date = osm.timestamp.empty() ? "unknown" : osm.timestamp;
  std::unordered_map<std::int64_t, NodeId> node_ids;
  auto graph_node = [&](std::int64_t osm_id) {
    auto it = node_ids.find(osm_id);
    if (it != node_ids.end()) return it->second;
    const OsmNode& n = osm.nodes.at(osm_id);
    return node_ids.emplace(osm_id, g.add_node({n.lat, n.lon}, osm_id)).first->second;
  };

  // 3-4. split, measure, direct
  for (const auto& u : usable) {
    const OsmWay& w = *u.way;
    bool explicit_oneway = false;
    const Dir dir = direction(w.tags, &explicit_oneway);
    if (dir != Dir::Both) ++rep.oneway_ways;
    double speed = parse_maxspeed_kph(tag(w.tags, "maxspeed"));
    if (speed <= 0)
      speed = opt.speeds.get_double(std::string("speed.") + to_string(u.road), default_speed_kph(u.road));
    const std::uint32_t name = g.intern_name(road_name(w.tags, opt.prefer_english_names));

    std::int64_t start = w.nodes.front();
    std::vector<LatLon> pts{{osm.nodes.at(start).lat, osm.nodes.at(start).lon}};
    double length = 0;
    for (std::size_t i = 1; i < w.nodes.size(); ++i) {
      const OsmNode& n = osm.nodes.at(w.nodes[i]);
      const LatLon p{n.lat, n.lon};
      length += haversine_m(pts.back(), p);
      pts.push_back(p);
      if (!is_vertex(w.nodes[i])) continue;  // shape point only
      if (w.nodes[i] == start) {
        ++rep.skipped_self_loops;
      } else {
        const double len = std::max(0.1, length);
        const NodeId a = graph_node(start), b = graph_node(w.nodes[i]);
        const auto geom = g.add_geometry(pts);
        if (dir != Dir::Backward) g.add_edge(a, b, len, speed, u.road, geom, false, name);
        if (dir != Dir::Forward) g.add_edge(b, a, len, speed, u.road, geom, true, name);
      }
      start = w.nodes[i];
      pts.assign(1, p);
      length = 0;
    }
  }
  rep.edges_before_scc = g.num_edges();

  // named places for the local search box
  std::set<std::pair<std::string, std::string>> seen;
  for (const auto& kv : osm.nodes) {
    const OsmNode& n = kv.second;
    if (n.tags.empty()) continue;
    const std::string nm = road_name(n.tags, opt.prefer_english_names);
    const std::string kind = place_kind(n.tags);
    if (nm.empty() || kind.empty() || !seen.insert({nm, kind}).second) continue;
    g.places.push_back({nm, {n.lat, n.lon}, kind});
  }
  std::sort(g.places.begin(), g.places.end(), [](const Place& a, const Place& b) {
    return a.name != b.name ? a.name < b.name : a.kind < b.kind;
  });
  rep.places = g.places.size();

  // 5. strongly connected component
  if (opt.keep_largest_scc && g.num_nodes() > 0) {
    SccFilterResult f = keep_largest_scc(g);
    rep.nodes_removed_by_scc = f.nodes_removed;
    rep.edges_removed_by_scc = f.edges_removed;
    out.graph = std::move(f.graph);
  } else {
    out.graph = std::move(g);
  }
  rep.final_nodes = out.graph.num_nodes();
  rep.final_edges = out.graph.num_edges();
  return out;
}

}  // namespace mapx

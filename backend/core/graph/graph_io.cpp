#include "graph/graph_io.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace mapx {

namespace {

std::string clean(std::string s) {
  for (char& c : s)
    if (c == '\n' || c == '\r' || c == '\t') c = ' ';
  return s;
}

struct Cursor {
  const char* p;
  double num() {
    char* end = nullptr;
    const double v = std::strtod(p, &end);
    if (end == p) throw std::runtime_error("graph file: expected a number");
    p = end;
    return v;
  }
  long long integer() {
    char* end = nullptr;
    const long long v = std::strtoll(p, &end, 10);
    if (end == p) throw std::runtime_error("graph file: expected an integer");
    p = end;
    return v;
  }
};

std::string expect_header(std::ifstream& in, const char* tag, long long* count) {
  std::string line;
  if (!std::getline(in, line)) throw std::runtime_error(std::string("graph file: missing section ") + tag);
  std::istringstream ss(line);
  std::string t;
  ss >> t;
  if (t != tag) throw std::runtime_error(std::string("graph file: expected section ") + tag + ", got " + t);
  if (count) ss >> *count;
  return line;
}

}  // namespace

void save_graph(const Graph& g, const std::string& path) {
  std::unique_ptr<std::FILE, int (*)(std::FILE*)> f(std::fopen(path.c_str(), "wb"), std::fclose);
  if (!f) throw std::runtime_error("cannot write graph file: " + path);
  std::FILE* o = f.get();
  std::fprintf(o, "MAPXGRAPH 1\n");
  std::fprintf(o, "META synthetic %d\n", g.meta.synthetic ? 1 : 0);
  std::fprintf(o, "META source %s\n", clean(g.meta.source).c_str());
  std::fprintf(o, "META date %s\n", clean(g.meta.data_date).c_str());
  std::fprintf(o, "META description %s\n", clean(g.meta.description).c_str());
  std::fprintf(o, "NODES %zu\n", g.num_nodes());
  for (NodeId i = 0; i < g.num_nodes(); ++i)
    std::fprintf(o, "%.7f %.7f %lld\n", g.pos(i).lat, g.pos(i).lon, static_cast<long long>(g.osm_id(i)));
  std::fprintf(o, "GEOMS %zu\n", g.num_geometries());
  for (std::uint32_t i = 0; i < g.num_geometries(); ++i) {
    const auto& pts = g.raw_geometry(i);
    std::fprintf(o, "%zu", pts.size());
    for (const auto& p : pts) std::fprintf(o, " %.7f %.7f", p.lat, p.lon);
    std::fprintf(o, "\n");
  }
  std::fprintf(o, "NAMES %zu\n", g.num_names());
  for (std::uint32_t i = 0; i < g.num_names(); ++i) std::fprintf(o, "%s\n", clean(g.name(i)).c_str());
  std::fprintf(o, "EDGES %zu\n", g.num_edges());
  for (EdgeId id = 0; id < g.num_edges(); ++id) {
    const Edge& e = g.edge(id);
    const long long geom = e.geom == kNoGeom ? -1 : static_cast<long long>(e.geom);
    std::fprintf(o, "%u %u %.3f %.2f %d %lld %d %u\n", g.edge_from(id), e.to, e.length_m,
                 static_cast<double>(e.base_speed_kph), static_cast<int>(e.road), geom,
                 e.reversed ? 1 : 0, e.name);
  }
  std::fprintf(o, "PLACES %zu\n", g.places.size());
  for (const auto& p : g.places)
    std::fprintf(o, "%.7f %.7f %s\t%s\n", p.pos.lat, p.pos.lon, clean(p.kind).c_str(), clean(p.name).c_str());
  std::fprintf(o, "END\n");
}

Graph load_graph(const std::string& path) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot open graph file: " + path);
  std::string line;
  if (!std::getline(in, line) || line.rfind("MAPXGRAPH 1", 0) != 0)
    throw std::runtime_error("not a MapX graph file (bad header): " + path);
  Graph g;
  // META lines until NODES
  while (true) {
    const auto pos = in.tellg();
    if (!std::getline(in, line)) throw std::runtime_error("graph file: truncated");
    if (line.rfind("META ", 0) != 0) { in.seekg(pos); break; }
    const std::string rest = line.substr(5);
    const auto sp = rest.find(' ');
    const std::string key = rest.substr(0, sp);
    const std::string val = sp == std::string::npos ? "" : rest.substr(sp + 1);
    if (key == "synthetic") g.meta.synthetic = (val == "1");
    else if (key == "source") g.meta.source = val;
    else if (key == "date") g.meta.data_date = val;
    else if (key == "description") g.meta.description = val;
  }
  long long n = 0;
  expect_header(in, "NODES", &n);
  for (long long i = 0; i < n; ++i) {
    if (!std::getline(in, line)) throw std::runtime_error("graph file: truncated nodes");
    Cursor c{line.c_str()};
    LatLon p;
    p.lat = c.num(); p.lon = c.num();
    g.add_node(p, c.integer());
  }
  expect_header(in, "GEOMS", &n);
  for (long long i = 0; i < n; ++i) {
    if (!std::getline(in, line)) throw std::runtime_error("graph file: truncated geometries");
    Cursor c{line.c_str()};
    const long long k = c.integer();
    std::vector<LatLon> pts;
    pts.reserve(static_cast<std::size_t>(k));
    for (long long j = 0; j < k; ++j) { LatLon p; p.lat = c.num(); p.lon = c.num(); pts.push_back(p); }
    g.add_geometry(std::move(pts));
  }
  expect_header(in, "NAMES", &n);
  std::vector<std::string> names;
  for (long long i = 0; i < n; ++i) {
    if (!std::getline(in, line)) throw std::runtime_error("graph file: truncated names");
    if (!line.empty() && line.back() == '\r') line.pop_back();
    names.push_back(line);
  }
  // Names are re-interned in file order, so indices are preserved when names are unique.
  std::vector<std::uint32_t> name_map(names.size());
  for (std::size_t i = 0; i < names.size(); ++i) name_map[i] = g.intern_name(names[i]);
  expect_header(in, "EDGES", &n);
  for (long long i = 0; i < n; ++i) {
    if (!std::getline(in, line)) throw std::runtime_error("graph file: truncated edges");
    Cursor c{line.c_str()};
    const auto from = static_cast<NodeId>(c.integer());
    const auto to = static_cast<NodeId>(c.integer());
    const double len = c.num();
    const double speed = c.num();
    const int road = static_cast<int>(c.integer());
    const long long geom = c.integer();
    const bool rev = c.integer() != 0;
    const auto name = static_cast<std::size_t>(c.integer());
    if (name >= name_map.size() || from >= g.num_nodes() || to >= g.num_nodes())
      throw std::runtime_error("graph file: edge refers to a missing node or name");
    g.add_edge(from, to, len, speed, static_cast<RoadType>(road),
               geom < 0 ? kNoGeom : static_cast<std::uint32_t>(geom), rev, name_map[name]);
  }
  expect_header(in, "PLACES", &n);
  for (long long i = 0; i < n; ++i) {
    if (!std::getline(in, line)) throw std::runtime_error("graph file: truncated places");
    Cursor c{line.c_str()};
    Place p;
    p.pos.lat = c.num(); p.pos.lon = c.num();
    std::string rest(c.p);
    const auto tab = rest.find('\t');
    if (tab == std::string::npos) continue;
    std::size_t a = rest.find_first_not_of(' ');
    p.kind = rest.substr(a == std::string::npos ? 0 : a, tab - (a == std::string::npos ? 0 : a));
    p.name = rest.substr(tab + 1);
    if (!p.name.empty() && p.name.back() == '\r') p.name.pop_back();
    g.places.push_back(std::move(p));
  }
  return g;
}

}  // namespace mapx

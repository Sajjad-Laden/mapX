#include "graph/graph.hpp"

#include <algorithm>
#include <stdexcept>

namespace mapx {

NodeId Graph::add_node(const LatLon& pos, std::int64_t osm_id) {
  pos_.push_back(pos);
  osm_.push_back(osm_id);
  adj_.emplace_back();
  return static_cast<NodeId>(pos_.size() - 1);
}

std::uint32_t Graph::add_geometry(std::vector<LatLon> polyline) {
  geoms_.push_back(std::move(polyline));
  return static_cast<std::uint32_t>(geoms_.size() - 1);
}

std::uint32_t Graph::intern_name(const std::string& name) {
  auto it = name_ids_.find(name);
  if (it != name_ids_.end()) return it->second;
  names_.push_back(name);
  const auto idx = static_cast<std::uint32_t>(names_.size() - 1);
  name_ids_.emplace(name, idx);
  return idx;
}

EdgeId Graph::add_edge(NodeId from, NodeId to, double length_m, double speed_kph, RoadType road,
                       std::uint32_t geom, bool reversed, std::uint32_t name) {
  if (from >= pos_.size() || to >= pos_.size()) throw std::out_of_range("add_edge: bad node id");
  Edge e;
  e.to = to;
  e.id = static_cast<EdgeId>(edge_index_.size());
  e.length_m = length_m;
  e.base_speed_kph = static_cast<float>(speed_kph);
  e.road = road;
  e.reversed = reversed;
  e.geom = geom;
  e.name = name;
  adj_[from].push_back(e);
  edge_index_.emplace_back(from, static_cast<std::uint32_t>(adj_[from].size() - 1));
  return e.id;
}

std::vector<LatLon> Graph::edge_geometry(EdgeId id) const {
  const Edge& e = edge(id);
  if (e.geom == kNoGeom) return {pos_[edge_from(id)], pos_[e.to]};
  std::vector<LatLon> pts = geoms_[e.geom];
  if (e.reversed) std::reverse(pts.begin(), pts.end());
  return pts;
}

double Graph::max_speed_kph() const {
  double m = 0;
  for (const auto& list : adj_)
    for (const auto& e : list) m = std::max<double>(m, e.base_speed_kph);
  return m;
}

BBox Graph::bbox() const {
  BBox b;
  for (const auto& p : pos_) b.extend(p);
  return b;
}

std::size_t Graph::approx_bytes() const {
  std::size_t bytes = pos_.size() * (sizeof(LatLon) + sizeof(std::int64_t) + sizeof(std::vector<Edge>));
  bytes += edge_index_.size() * (sizeof(Edge) + sizeof(std::pair<NodeId, std::uint32_t>));
  for (const auto& g : geoms_) bytes += g.size() * sizeof(LatLon) + sizeof(g);
  for (const auto& n : names_) bytes += n.size() + sizeof(n);
  return bytes;
}

std::vector<int> strongly_connected_components(const Graph& g, int* num_components) {
  const std::size_t n = g.num_nodes();
  std::vector<int> index(n, -1), low(n, 0), comp(n, -1);
  std::vector<char> on_stack(n, 0);
  std::vector<NodeId> stack;
  struct Frame { NodeId v; std::size_t next; };
  std::vector<Frame> calls;
  int counter = 0, ncomp = 0;
  for (NodeId s = 0; s < n; ++s) {
    if (index[s] != -1) continue;
    index[s] = low[s] = counter++;
    stack.push_back(s);
    on_stack[s] = 1;
    calls.push_back({s, 0});
    while (!calls.empty()) {
      const NodeId v = calls.back().v;
      const auto& adj = g.out_edges(v);
      if (calls.back().next < adj.size()) {
        const NodeId w = adj[calls.back().next++].to;
        if (index[w] == -1) {
          index[w] = low[w] = counter++;
          stack.push_back(w);
          on_stack[w] = 1;
          calls.push_back({w, 0});
        } else if (on_stack[w]) {
          low[v] = std::min(low[v], index[w]);
        }
      } else {
        if (low[v] == index[v]) {
          while (true) {
            const NodeId w = stack.back();
            stack.pop_back();
            on_stack[w] = 0;
            comp[w] = ncomp;
            if (w == v) break;
          }
          ++ncomp;
        }
        calls.pop_back();
        if (!calls.empty()) {
          const NodeId parent = calls.back().v;
          low[parent] = std::min(low[parent], low[v]);
        }
      }
    }
  }
  if (num_components) *num_components = ncomp;
  return comp;
}

SccFilterResult keep_largest_scc(const Graph& g) {
  SccFilterResult out;
  int ncomp = 0;
  const auto comp = strongly_connected_components(g, &ncomp);
  out.old_to_new.assign(g.num_nodes(), kNoNode);
  Graph& h = out.graph;
  h.meta = g.meta;
  h.places = g.places;
  if (g.num_nodes() == 0) return out;
  std::vector<std::size_t> sizes(static_cast<std::size_t>(ncomp), 0);
  for (int c : comp) ++sizes[static_cast<std::size_t>(c)];
  const int best = static_cast<int>(std::max_element(sizes.begin(), sizes.end()) - sizes.begin());

  for (NodeId v = 0; v < g.num_nodes(); ++v)
    if (comp[v] == best) out.old_to_new[v] = h.add_node(g.pos(v), g.osm_id(v));

  std::unordered_map<std::uint32_t, std::uint32_t> geom_map, name_map;
  name_map[0] = 0;
  // Edges are copied in ascending old-id order so the result is deterministic.
  for (EdgeId id = 0; id < g.num_edges(); ++id) {
    const NodeId from = g.edge_from(id);
    const Edge& e = g.edge(id);
    if (out.old_to_new[from] == kNoNode || out.old_to_new[e.to] == kNoNode) { ++out.edges_removed; continue; }
    std::uint32_t geom = kNoGeom;
    if (e.geom != kNoGeom) {
      auto it = geom_map.find(e.geom);
      if (it == geom_map.end()) it = geom_map.emplace(e.geom, h.add_geometry(g.raw_geometry(e.geom))).first;
      geom = it->second;
    }
    auto nit = name_map.find(e.name);
    if (nit == name_map.end()) nit = name_map.emplace(e.name, h.intern_name(g.name(e.name))).first;
    h.add_edge(out.old_to_new[from], out.old_to_new[e.to], e.length_m, e.base_speed_kph, e.road,
               geom, e.reversed, nit->second);
  }
  out.nodes_removed = g.num_nodes() - h.num_nodes();
  return out;
}

}  // namespace mapx

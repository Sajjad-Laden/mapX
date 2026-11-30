#include "algorithms/shortest_path.hpp"

#include <algorithm>
#include <chrono>
#include <functional>
#include <queue>

namespace mapx {

namespace {

using Clock = std::chrono::steady_clock;
double ms_since(Clock::time_point t0) {
  return std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
}

struct HeapItem {
  double key;
  NodeId node;
  bool operator>(const HeapItem& o) const { return key > o.key; }
};
using MinHeap = std::priority_queue<HeapItem, std::vector<HeapItem>, std::greater<HeapItem>>;

// Walks parent edges back from dst. Guards against cycles (possible with negative cycles).
bool reconstruct(const Graph& g, const std::vector<EdgeId>& parent_edge, NodeId src, NodeId dst,
                 PathResult& out) {
  std::vector<NodeId> nodes{dst};
  std::vector<EdgeId> edges;
  NodeId cur = dst;
  std::size_t guard = 0;
  while (cur != src) {
    const EdgeId e = parent_edge[cur];
    if (e == kNoEdge || ++guard > g.num_nodes()) return false;
    edges.push_back(e);
    cur = g.edge_from(e);
    nodes.push_back(cur);
  }
  std::reverse(nodes.begin(), nodes.end());
  std::reverse(edges.begin(), edges.end());
  out.nodes = std::move(nodes);
  out.edges = std::move(edges);
  return true;
}

bool valid_endpoints(const Graph& g, NodeId src, NodeId dst) {
  return src < g.num_nodes() && dst < g.num_nodes();
}

}  // namespace

PathResult dijkstra(const Graph& g, const Weights& w, NodeId src, NodeId dst) {
  const auto t0 = Clock::now();
  PathResult res;
  if (!valid_endpoints(g, src, dst)) return res;
  const std::size_t n = g.num_nodes();
  std::vector<double> dist(n, kInf);
  std::vector<EdgeId> parent_edge(n, kNoEdge);
  std::vector<char> done(n, 0);
  MinHeap pq;
  SearchStats& st = res.stats;
  dist[src] = 0;
  pq.push({0.0, src});
  st.heap_pushes = 1;
  st.peak_heap = 1;
  while (!pq.empty()) {
    const HeapItem top = pq.top();
    pq.pop();
    const NodeId u = top.node;
    if (done[u]) continue;  // stale entry (lazy deletion)
    done[u] = 1;
    ++st.nodes_expanded;
    if (u == dst) break;
    for (const Edge& e : g.out_edges(u)) {
      ++st.relaxations;
      if (done[e.to]) continue;
      const double nd = dist[u] + w[e.id];
      if (nd < dist[e.to]) {
        dist[e.to] = nd;
        parent_edge[e.to] = e.id;
        pq.push({nd, e.to});
        ++st.heap_pushes;
        st.peak_heap = std::max<std::uint64_t>(st.peak_heap, pq.size());
      }
    }
  }
  if (dist[dst] < kInf && reconstruct(g, parent_edge, src, dst, res)) {
    res.found = true;
    res.cost = dist[dst];
  }
  st.working_bytes = n * (sizeof(double) + sizeof(EdgeId) + 1) + st.peak_heap * sizeof(HeapItem);
  st.runtime_ms = ms_since(t0);
  return res;
}

std::vector<double> dijkstra_all(const Graph& g, const Weights& w, NodeId src) {
  std::vector<double> dist(g.num_nodes(), kInf);
  if (src >= g.num_nodes()) return dist;
  std::vector<char> done(g.num_nodes(), 0);
  MinHeap pq;
  dist[src] = 0;
  pq.push({0.0, src});
  while (!pq.empty()) {
    const HeapItem top = pq.top();
    pq.pop();
    if (done[top.node]) continue;
    done[top.node] = 1;
    for (const Edge& e : g.out_edges(top.node)) {
      const double nd = dist[top.node] + w[e.id];
      if (nd < dist[e.to]) { dist[e.to] = nd; pq.push({nd, e.to}); }
    }
  }
  return dist;
}

double min_cost_per_meter(const Graph& g, const Weights& w) {
  double best = kInf;
  for (NodeId u = 0; u < g.num_nodes(); ++u)
    for (const Edge& e : g.out_edges(u))
      if (e.length_m > 0) best = std::min(best, w[e.id] / e.length_m);
  return best == kInf ? 0.0 : best;
}

PathResult astar(const Graph& g, const Weights& w, NodeId src, NodeId dst, double cost_per_meter) {
  const auto t0 = Clock::now();
  PathResult res;
  if (!valid_endpoints(g, src, dst)) return res;
  const std::size_t n = g.num_nodes();
  const LatLon goal = g.pos(dst);
  auto h = [&](NodeId u) { return haversine_m(g.pos(u), goal) * cost_per_meter; };
  std::vector<double> gscore(n, kInf);
  std::vector<EdgeId> parent_edge(n, kNoEdge);
  std::vector<char> closed(n, 0);
  MinHeap pq;  // key = f = g + h
  SearchStats& st = res.stats;
  gscore[src] = 0;
  pq.push({h(src), src});
  st.heap_pushes = 1;
  st.peak_heap = 1;
  while (!pq.empty()) {
    const NodeId u = pq.top().node;
    pq.pop();
    if (closed[u]) continue;
    closed[u] = 1;  // consistent heuristic => g(u) is final when u is popped
    ++st.nodes_expanded;
    if (u == dst) break;
    for (const Edge& e : g.out_edges(u)) {
      ++st.relaxations;
      if (closed[e.to]) continue;
      const double ng = gscore[u] + w[e.id];
      if (ng < gscore[e.to]) {
        gscore[e.to] = ng;
        parent_edge[e.to] = e.id;
        pq.push({ng + h(e.to), e.to});
        ++st.heap_pushes;
        st.peak_heap = std::max<std::uint64_t>(st.peak_heap, pq.size());
      }
    }
  }
  if (gscore[dst] < kInf && reconstruct(g, parent_edge, src, dst, res)) {
    res.found = true;
    res.cost = gscore[dst];
  }
  st.working_bytes = n * (sizeof(double) + sizeof(EdgeId) + 1) + st.peak_heap * sizeof(HeapItem);
  st.runtime_ms = ms_since(t0);
  return res;
}

PathResult bellman_ford(const Graph& g, const Weights& w, NodeId src, NodeId dst,
                        double max_runtime_ms) {
  const auto t0 = Clock::now();
  PathResult res;
  if (!valid_endpoints(g, src, dst)) return res;
  const std::size_t n = g.num_nodes();
  std::vector<double> dist(n, kInf);
  std::vector<EdgeId> parent_edge(n, kNoEdge);
  SearchStats& st = res.stats;
  dist[src] = 0;
  // At most n-1 passes are needed; pass n only detects negative cycles.
  for (std::size_t pass = 1; pass <= n; ++pass) {
    bool changed = false;
    for (NodeId u = 0; u < n; ++u) {
      if (dist[u] == kInf) continue;
      ++st.nodes_expanded;
      for (const Edge& e : g.out_edges(u)) {
        ++st.relaxations;
        const double nd = dist[u] + w[e.id];
        if (nd < dist[e.to]) { dist[e.to] = nd; parent_edge[e.to] = e.id; changed = true; }
      }
    }
    st.passes = static_cast<std::uint32_t>(pass);
    if (!changed) break;                    // converged (early termination)
    if (pass == n) st.negative_cycle = true;  // still improving after n-1 passes
    if (max_runtime_ms > 0 && ms_since(t0) > max_runtime_ms) { st.timed_out = true; break; }
  }
  if (!st.negative_cycle && !st.timed_out && dist[dst] < kInf && reconstruct(g, parent_edge, src, dst, res)) {
    res.found = true;
    res.cost = dist[dst];
  }
  st.working_bytes = n * (sizeof(double) + sizeof(EdgeId));
  st.runtime_ms = ms_since(t0);
  return res;
}

}  // namespace mapx

#include "routing/route_service.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace mapx {

namespace {

const char* maneuver_for(double delta_deg) {
  const double a = std::fabs(delta_deg);
  if (a < 20) return "continue";
  if (a < 60) return delta_deg > 0 ? "slight_right" : "slight_left";
  if (a < 135) return delta_deg > 0 ? "right" : "left";
  return delta_deg > 0 ? "sharp_right" : "sharp_left";
}

const char* condition_for(double mean_factor) {
  if (mean_factor >= 0.85) return "low";
  if (mean_factor >= 0.5) return "medium";
  return "high";
}

double path_length(const Graph& g, const std::vector<EdgeId>& edges) {
  double s = 0;
  for (EdgeId e : edges) s += g.edge(e).length_m;
  return s;
}

}  // namespace

RouteService::RouteService(std::shared_ptr<const Graph> graph,
                           std::shared_ptr<const TrafficProvider> provider, ServiceConfig cfg)
    : graph_(std::move(graph)), provider_(std::move(provider)), cfg_(cfg),
      grid_(graph_->positions()), gazetteer_(*graph_) {
  distance_.w = distance_weights(*graph_);
  distance_.cost_per_meter = min_cost_per_meter(*graph_, distance_.w);
  time_free_.w = time_weights(*graph_, nullptr);
  time_free_.cost_per_meter = min_cost_per_meter(*graph_, time_free_.w);
}

SnapResult RouteService::snap(const LatLon& p) const {
  if (!std::isfinite(p.lat) || !std::isfinite(p.lon) || p.lat < -90 || p.lat > 90 || p.lon < -180 || p.lon > 180)
    throw ApiError(400, "invalid_coordinates", "latitude must be in [-90, 90] and longitude in [-180, 180]");
  const auto hit = grid_.nearest(p, cfg_.max_snap_m);
  if (hit.id == kNoNode)
    throw ApiError(422, "outside_coverage",
                   "no road within " + std::to_string(static_cast<int>(cfg_.max_snap_m)) +
                       " m of this location; pick a point on the loaded road network");
  SnapResult r;
  r.node = hit.id;
  r.requested = p;
  r.snapped = graph_->pos(hit.id);
  r.offset_m = hit.dist_m;
  return r;
}

std::shared_ptr<const TrafficSnapshot> RouteService::traffic_snapshot(const TrafficQuery& q) const {
  return context(q)->snapshot;
}

std::shared_ptr<const RouteService::TrafficContext> RouteService::context(const TrafficQuery& q) const {
  const std::pair<int, std::uint64_t> key{static_cast<int>(q.scenario), q.seed};
  {
    std::lock_guard<std::mutex> lock(mu_);
    auto it = cache_.find(key);
    if (it != cache_.end()) return it->second;
  }
  auto ctx = std::make_shared<TrafficContext>();
  ctx->snapshot = provider_->snapshot(q);  // may throw ApiError (live provider)
  ctx->time.w = time_weights(*graph_, ctx->snapshot.get());
  ctx->time.cost_per_meter = min_cost_per_meter(*graph_, ctx->time.w);
  std::lock_guard<std::mutex> lock(mu_);
  if (cache_.emplace(key, ctx).second) {
    cache_order_.push_back(key);
    if (cache_order_.size() > 8) {  // small FIFO cache: bounded memory
      cache_.erase(cache_order_.front());
      cache_order_.erase(cache_order_.begin());
    }
  }
  return ctx;
}

PathResult RouteService::run(Algorithm a, const WeightSet& ws, NodeId s, NodeId t) const {
  switch (a) {
    case Algorithm::Dijkstra: return dijkstra(*graph_, ws.w, s, t);
    case Algorithm::AStar: return astar(*graph_, ws.w, s, t, ws.cost_per_meter);
    case Algorithm::BellmanFord: return bellman_ford(*graph_, ws.w, s, t, cfg_.bellman_ford_budget_ms);
  }
  return {};
}

void RouteService::validate(const RouteRequest& req) const {
  if (req.alternatives < 0 || req.alternatives > cfg_.max_alternatives)
    throw ApiError(400, "bad_request", "alternatives must be between 0 and " + std::to_string(cfg_.max_alternatives));
}

RouteResult RouteService::describe(const PathResult& path, const std::string& id, const std::string& kind,
                                   Metric metric, Algorithm algo, const TrafficSnapshot* snap) const {
  const Graph& g = *graph_;
  RouteResult r;
  r.id = id;
  r.kind = kind;
  r.metric = metric;
  r.algorithm = algo;
  r.edges = path.edges;
  r.stats = path.stats;
  r.segments = path.edges.size();

  double weighted_factor = 0;
  for (EdgeId e : path.edges) {
    const Edge& ed = g.edge(e);
    const double f = snap ? snap->speed_factor[e] : 1.0;
    r.distance_m += ed.length_m;
    r.duration_s += travel_time_seconds(ed.length_m, ed.base_speed_kph, f);
    r.duration_free_s += travel_time_seconds(ed.length_m, ed.base_speed_kph, 1.0);
    weighted_factor += f * ed.length_m;
  }
  r.mean_speed_factor = r.distance_m > 0 ? weighted_factor / r.distance_m : 1.0;
  r.traffic_condition = snap ? condition_for(r.mean_speed_factor) : "not_applied";

  // Geometry: concatenate edge polylines, dropping the duplicated joint point.
  for (EdgeId e : path.edges) {
    auto pts = g.edge_geometry(e);
    const std::size_t from = r.geometry.empty() ? 0 : 1;
    r.geometry.insert(r.geometry.end(), pts.begin() + static_cast<std::ptrdiff_t>(from), pts.end());
  }
  if (path.edges.empty() && !path.nodes.empty()) r.geometry.push_back(g.pos(path.nodes.front()));

  // Steps: merge consecutive edges with the same road name; maneuver from the bearing change.
  RouteStep cur;
  std::uint32_t cur_name = 0;
  bool open = false;
  std::vector<LatLon> prev_last_seg;  // last two points of the previous step's last edge
  auto last_two = [](const std::vector<LatLon>& pts) {
    return std::vector<LatLon>{pts[pts.size() - 2], pts[pts.size() - 1]};
  };
  for (std::size_t i = 0; i < path.edges.size(); ++i) {
    const EdgeId e = path.edges[i];
    const Edge& ed = g.edge(e);
    const auto pts = g.edge_geometry(e);
    const double f = snap ? snap->speed_factor[e] : 1.0;
    const TrafficLevel lv = snap ? snap->level[e] : TrafficLevel::Low;
    if (!open || ed.name != cur_name) {
      if (open) r.steps.push_back(cur);
      cur = RouteStep{};
      cur_name = ed.name;
      cur.road = g.name(ed.name);
      cur.road_type = ed.road;
      if (i == 0) {
        cur.maneuver = "depart";
      } else {
        const double b_in = bearing_deg(prev_last_seg[0], prev_last_seg[1]);
        const double b_out = bearing_deg(pts[0], pts[1]);
        cur.maneuver = maneuver_for(signed_angle_diff_deg(b_in, b_out));
      }
      open = true;
    }
    cur.distance_m += ed.length_m;
    cur.duration_s += travel_time_seconds(ed.length_m, ed.base_speed_kph, f);
    if (static_cast<int>(lv) > static_cast<int>(cur.traffic)) cur.traffic = lv;
    prev_last_seg = last_two(pts);
  }
  if (open) r.steps.push_back(cur);
  RouteStep arrive;
  arrive.maneuver = "arrive";
  r.steps.push_back(arrive);
  return r;
}

RouteResponse RouteService::route(const RouteRequest& req) const {
  validate(req);
  RouteResponse resp;
  resp.origin = snap(req.origin);
  resp.destination = snap(req.destination);
  if (resp.origin.node == resp.destination.node)
    throw ApiError(422, "same_location", "origin and destination snap to the same road node");

  std::shared_ptr<const TrafficContext> ctx;
  if (req.use_traffic) ctx = context(req.traffic);
  const TrafficSnapshot* snap_ptr = ctx ? ctx->snapshot.get() : nullptr;
  resp.traffic.applied = ctx != nullptr;
  if (ctx) {
    resp.traffic.source = ctx->snapshot->source;
    resp.traffic.scenario = to_string(ctx->snapshot->scenario);
    resp.traffic.seed = ctx->snapshot->seed;
    resp.traffic.label = ctx->snapshot->label;
  } else {
    resp.traffic.label = "Traffic not applied (free-flow base speeds)";
  }
  const WeightSet& time_ws = ctx ? ctx->time : time_free_;
  const NodeId s = resp.origin.node, t = resp.destination.node;

  struct Primary { std::string id, kind; Metric metric; Algorithm algo; const WeightSet* ws; PathResult path; };
  std::vector<Primary> primaries;
  if (req.mode != RouteMode::Fastest)
    primaries.push_back({"shortest", "shortest", Metric::Distance,
                         req.algorithm_auto ? Algorithm::Dijkstra : req.algorithm, &distance_, {}});
  if (req.mode != RouteMode::Shortest)
    primaries.push_back({"fastest", "fastest", Metric::Time,
                         req.algorithm_auto ? Algorithm::AStar : req.algorithm, &time_ws, {}});
  for (auto& p : primaries) {
    p.path = run(p.algo, *p.ws, s, t);
    if (!p.path.found) {
      if (p.path.stats.timed_out)
        throw ApiError(504, "search_timeout", "the selected algorithm exceeded its time budget");
      throw ApiError(404, "no_route", "no route exists between these locations");
    }
    resp.routes.push_back(describe(p.path, p.id, p.kind, p.metric, p.algo, snap_ptr));
  }
  if (resp.routes.size() == 2 && resp.routes[0].edges == resp.routes[1].edges)
    resp.routes[1].same_as = "shortest";

  // Alternatives: penalty method on the primary metric of the request.
  if (req.alternatives > 0) {
    const Primary& base = primaries.back();  // fastest if present, else shortest
    Weights penalized = base.ws->w;
    std::vector<std::vector<EdgeId>> accepted_edges{base.path.edges};
    std::vector<EdgeId> last = base.path.edges;
    const int max_attempts = 8 + 3 * req.alternatives;
    int found = 0;
    for (int attempt = 0; attempt < max_attempts && found < req.alternatives; ++attempt) {
      for (EdgeId e : last) penalized[e] *= cfg_.alt_penalty;
      WeightSet ws{penalized, base.ws->cost_per_meter};  // weights only grow => scale stays admissible
      PathResult cand = run(base.algo, ws, s, t);
      if (!cand.found) break;
      last = cand.edges;
      double orig_cost = 0;
      for (EdgeId e : cand.edges) orig_cost += base.ws->w[e];
      if (orig_cost > cfg_.alt_max_stretch * base.path.cost) continue;
      const double len = path_length(*graph_, cand.edges);
      bool distinct = true;
      for (const auto& prev : accepted_edges) {
        std::unordered_set<EdgeId> ps(prev.begin(), prev.end());
        double shared = 0;
        for (EdgeId e : cand.edges)
          if (ps.count(e)) shared += graph_->edge(e).length_m;
        if (len > 0 && shared / len >= cfg_.alt_max_overlap) { distinct = false; break; }
      }
      if (!distinct) continue;
      ++found;
      accepted_edges.push_back(cand.edges);
      resp.routes.push_back(describe(cand, "alt" + std::to_string(found), "alternative", base.metric,
                                     base.algo, snap_ptr));
    }
  }
  return resp;
}

CompareResponse RouteService::compare(const RouteRequest& req) const {
  CompareResponse out;
  out.origin = snap(req.origin);
  out.destination = snap(req.destination);
  if (out.origin.node == out.destination.node)
    throw ApiError(422, "same_location", "origin and destination snap to the same road node");
  std::shared_ptr<const TrafficContext> ctx;
  if (req.use_traffic) ctx = context(req.traffic);
  out.traffic.applied = ctx != nullptr;
  if (ctx) {
    out.traffic.source = ctx->snapshot->source;
    out.traffic.scenario = to_string(ctx->snapshot->scenario);
    out.traffic.seed = ctx->snapshot->seed;
    out.traffic.label = ctx->snapshot->label;
  }
  const WeightSet& time_ws = ctx ? ctx->time : time_free_;
  for (Metric m : {Metric::Distance, Metric::Time}) {
    const WeightSet& ws = m == Metric::Distance ? distance_ : time_ws;
    double ref = -1;
    for (Algorithm a : {Algorithm::Dijkstra, Algorithm::AStar, Algorithm::BellmanFord}) {
      PathResult p = run(a, ws, out.origin.node, out.destination.node);
      CompareRow row{m, a, p.found, p.cost, p.stats};
      out.rows.push_back(row);
      if (p.found) {
        if (ref < 0) ref = p.cost;
        else if (std::fabs(p.cost - ref) > 1e-6 * std::max(1.0, ref)) out.costs_agree = false;
      }
    }
  }
  return out;
}

}  // namespace mapx

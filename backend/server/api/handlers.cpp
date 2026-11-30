#include "api/handlers.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <functional>
#include <unordered_map>

#include "api/json_writer.hpp"

namespace mapx {

namespace {

[[noreturn]] void bad(const std::string& msg) { throw ApiError(400, "bad_request", msg); }

std::string get(const Params& p, const std::string& k, const std::string& def = "") {
  auto it = p.find(k);
  return it == p.end() ? def : it->second;
}

double need_double(const Params& p, const std::string& k) {
  auto it = p.find(k);
  if (it == p.end() || it->second.empty()) bad("missing required parameter '" + k + "'");
  char* end = nullptr;
  errno = 0;
  const double v = std::strtod(it->second.c_str(), &end);
  if (end == it->second.c_str() || *end != '\0' || errno == ERANGE || !std::isfinite(v))
    bad("parameter '" + k + "' must be a finite number");
  return v;
}

double opt_double(const Params& p, const std::string& k, double def) {
  return p.count(k) ? need_double(p, k) : def;
}

bool parse_bool(const std::string& s, bool def) {
  if (s.empty()) return def;
  if (s == "on" || s == "true" || s == "1" || s == "yes") return true;
  if (s == "off" || s == "false" || s == "0" || s == "no") return false;
  bad("boolean parameter must be on/off");
}

RouteRequest parse_route_request(const Params& p, const ServiceConfig& cfg) {
  RouteRequest rq;
  rq.origin = {need_double(p, "olat"), need_double(p, "olon")};
  rq.destination = {need_double(p, "dlat"), need_double(p, "dlon")};
  const std::string mode = get(p, "mode", "both");
  if (mode == "both") rq.mode = RouteMode::Both;
  else if (mode == "shortest") rq.mode = RouteMode::Shortest;
  else if (mode == "fastest") rq.mode = RouteMode::Fastest;
  else bad("mode must be shortest, fastest or both");
  const std::string algo = get(p, "algorithm", "auto");
  if (algo == "auto") rq.algorithm_auto = true;
  else {
    rq.algorithm_auto = false;
    if (algo == "dijkstra") rq.algorithm = Algorithm::Dijkstra;
    else if (algo == "astar") rq.algorithm = Algorithm::AStar;
    else if (algo == "bellman_ford") rq.algorithm = Algorithm::BellmanFord;
    else bad("algorithm must be auto, dijkstra, astar or bellman_ford");
  }
  const std::string alts = get(p, "alternatives", "0");
  char* end = nullptr;
  const long a = std::strtol(alts.c_str(), &end, 10);
  if (alts.empty() || *end != '\0') bad("alternatives must be an integer");
  rq.alternatives = static_cast<int>(a);
  rq.use_traffic = parse_bool(get(p, "traffic"), true);
  rq.traffic.scenario = cfg.default_scenario;
  rq.traffic.seed = cfg.default_seed;
  if (p.count("scenario") && !parse_scenario(p.at("scenario"), rq.traffic.scenario))
    bad("scenario must be free_flow, normal or peak");
  if (p.count("seed")) {
    const std::string& s = p.at("seed");
    if (s.empty() || s.find_first_not_of("0123456789") != std::string::npos || s.size() > 18)
      bad("seed must be a non-negative integer");
    rq.traffic.seed = std::strtoull(s.c_str(), nullptr, 10);
  }
  return rq;
}

void write_snap(JsonWriter& j, const SnapResult& s) {
  j.begin_object();
  j.field("node", s.node);
  j.field("lat", s.snapped.lat, 7);
  j.field("lon", s.snapped.lon, 7);
  j.field("offset_m", s.offset_m, 1);
  j.end_object();
}

void write_traffic_info(JsonWriter& j, const TrafficInfo& t) {
  j.begin_object();
  j.field("applied", t.applied);
  j.field("source", to_string(t.source));
  j.field("is_real_time", t.applied && t.source == TrafficSource::Live);
  j.field("scenario", t.scenario);
  j.field("seed", t.seed);
  j.field("label", t.label);
  j.end_object();
}

void write_stats(JsonWriter& j, const SearchStats& s) {
  j.begin_object();
  j.field("nodes_expanded", s.nodes_expanded);
  j.field("relaxations", s.relaxations);
  j.field("heap_pushes", s.heap_pushes);
  j.field("passes", s.passes);
  j.field("runtime_ms", s.runtime_ms, 3);
  j.field("working_bytes", s.working_bytes);
  j.field("timed_out", s.timed_out);
  j.end_object();
}

void write_route(JsonWriter& j, const RouteResult& r) {
  j.begin_object();
  j.field("id", r.id);
  j.field("kind", r.kind);
  j.key("same_as");
  if (r.same_as.empty()) j.null(); else j.value(r.same_as);
  j.field("metric", to_string(r.metric));
  j.field("algorithm", to_string(r.algorithm));
  j.field("distance_m", r.distance_m, 1);
  j.field("duration_s", r.duration_s, 1);
  j.field("duration_free_s", r.duration_free_s, 1);
  j.field("segments", r.segments);
  j.field("traffic_condition", r.traffic_condition);
  j.field("mean_speed_factor", r.mean_speed_factor, 3);
  j.key("stats");
  write_stats(j, r.stats);
  j.key("geometry").begin_object();
  j.field("type", "LineString");
  j.key("coordinates").begin_array();
  for (const auto& p : r.geometry) j.coordinate(p.lon, p.lat);
  j.end_array().end_object();
  j.key("steps").begin_array();
  for (const auto& s : r.steps) {
    j.begin_object();
    j.field("maneuver", s.maneuver);
    j.field("road", s.road);
    j.field("road_type", to_string(s.road_type));
    j.field("distance_m", s.distance_m, 1);
    j.field("duration_s", s.duration_s, 1);
    j.field("traffic", to_string(s.traffic));
    j.end_object();
  }
  j.end_array();
  j.end_object();
}

HttpResult ok(const JsonWriter& j) {
  HttpResult r;
  r.body = j.str();
  return r;
}

}  // namespace

HttpResult ApiHandlers::error(int status, const std::string& code, const std::string& message) const {
  JsonWriter j;
  j.begin_object().key("error").begin_object();
  j.field("code", code);
  j.field("message", message);
  j.end_object().end_object();
  HttpResult r;
  r.status = status;
  r.body = j.str();
  return r;
}

HttpResult ApiHandlers::not_found(const std::string& path) const {
  return error(404, "not_found", "no such endpoint: " + path);
}

namespace {
// Runs `fn`, converting exceptions into JSON error responses.
HttpResult guarded(const ApiHandlers& h, const std::function<HttpResult()>& fn) {
  try {
    return fn();
  } catch (const ApiError& e) {
    return h.error(e.status(), e.code(), e.what());
  } catch (const std::exception&) {
    return h.error(500, "internal_error", "unexpected server error");
  }
}
}  // namespace

HttpResult ApiHandlers::health() const {
  JsonWriter j;
  const Graph& g = svc_.graph();
  j.begin_object();
  j.field("status", "ok");
  j.field("version", version_);
  j.field("nodes", g.num_nodes());
  j.field("edges", g.num_edges());
  j.field("synthetic_data", g.meta.synthetic);
  j.end_object();
  return ok(j);
}

HttpResult ApiHandlers::graph_info() const {
  JsonWriter j;
  const Graph& g = svc_.graph();
  const BBox bb = g.bbox();
  j.begin_object();
  j.field("nodes", g.num_nodes());
  j.field("edges", g.num_edges());
  j.key("bbox").begin_object();
  j.field("min_lat", bb.min_lat, 6); j.field("min_lon", bb.min_lon, 6);
  j.field("max_lat", bb.max_lat, 6); j.field("max_lon", bb.max_lon, 6);
  j.end_object();
  j.key("center").begin_object();
  j.field("lat", (bb.min_lat + bb.max_lat) / 2, 6);
  j.field("lon", (bb.min_lon + bb.max_lon) / 2, 6);
  j.end_object();
  j.field("synthetic", g.meta.synthetic);
  j.field("source", g.meta.source);
  j.field("data_date", g.meta.data_date);
  j.field("description", g.meta.description);
  j.field("attribution", "Map data (c) OpenStreetMap contributors, ODbL");
  j.key("traffic").begin_object();
  j.key("providers").begin_array();
  j.begin_object();
  j.field("source", "simulated");
  j.field("available", svc_.provider().available());
  j.field("description", svc_.provider().description());
  j.end_object();
  j.begin_object();
  j.field("source", "live");
  j.field("available", live_.available());
  j.field("description", live_.description());
  j.end_object();
  j.end_array();
  j.key("scenarios").begin_array();
  j.value("free_flow").value("normal").value("peak");
  j.end_array();
  j.field("default_scenario", to_string(svc_.config().default_scenario));
  j.field("default_seed", svc_.config().default_seed);
  j.end_object();
  j.key("algorithms").begin_array();
  j.value("dijkstra").value("astar").value("bellman_ford");
  j.end_array();
  j.key("limits").begin_object();
  j.field("max_alternatives", svc_.config().max_alternatives);
  j.field("max_snap_m", svc_.config().max_snap_m, 0);
  j.end_object();
  j.end_object();
  return ok(j);
}

HttpResult ApiHandlers::snap(const Params& p) const {
  return guarded(*this, [&] {
    const SnapResult s = svc_.snap({need_double(p, "lat"), need_double(p, "lon")});
    JsonWriter j;
    write_snap(j, s);
    return ok(j);
  });
}

HttpResult ApiHandlers::places(const Params& p) const {
  return guarded(*this, [&] {
    const std::string q = get(p, "q");
    if (q.size() < 2) bad("q must be at least 2 characters");
    const auto hits = svc_.search_places(q, 8);
    JsonWriter j;
    j.begin_object().key("results").begin_array();
    for (const auto& h : hits) {
      j.begin_object();
      j.field("name", h.name);
      j.field("kind", h.kind);
      j.field("lat", h.pos.lat, 7);
      j.field("lon", h.pos.lon, 7);
      j.end_object();
    }
    j.end_array().end_object();
    return ok(j);
  });
}

HttpResult ApiHandlers::route(const Params& p) const {
  return guarded(*this, [&] {
    const RouteResponse resp = svc_.route(parse_route_request(p, svc_.config()));
    JsonWriter j;
    j.begin_object();
    j.key("traffic");
    write_traffic_info(j, resp.traffic);
    j.key("snapped").begin_object();
    j.key("origin"); write_snap(j, resp.origin);
    j.key("destination"); write_snap(j, resp.destination);
    j.end_object();
    j.key("routes").begin_array();
    for (const auto& r : resp.routes) write_route(j, r);
    j.end_array().end_object();
    return ok(j);
  });
}

HttpResult ApiHandlers::compare(const Params& p) const {
  return guarded(*this, [&] {
    const CompareResponse resp = svc_.compare(parse_route_request(p, svc_.config()));
    JsonWriter j;
    j.begin_object();
    j.key("traffic");
    write_traffic_info(j, resp.traffic);
    j.field("costs_agree", resp.costs_agree);
    j.key("rows").begin_array();
    for (const auto& r : resp.rows) {
      j.begin_object();
      j.field("metric", to_string(r.metric));
      j.field("algorithm", to_string(r.algorithm));
      j.field("found", r.found);
      j.field("cost", r.cost, 3);
      j.key("stats");
      write_stats(j, r.stats);
      j.end_object();
    }
    j.end_array().end_object();
    return ok(j);
  });
}

HttpResult ApiHandlers::traffic(const Params& p) const {
  return guarded(*this, [&] {
    const Graph& g = svc_.graph();
    BBox view;
    view.min_lat = need_double(p, "minlat"); view.min_lon = need_double(p, "minlon");
    view.max_lat = need_double(p, "maxlat"); view.max_lon = need_double(p, "maxlon");
    if (!view.valid()) bad("bounding box is inverted");
    const double zoom = opt_double(p, "zoom", 15);
    TrafficQuery q{svc_.config().default_scenario, svc_.config().default_seed};
    if (p.count("scenario") && !parse_scenario(p.at("scenario"), q.scenario))
      bad("scenario must be free_flow, normal or peak");
    if (p.count("seed")) {
      const std::string& s = p.at("seed");
      if (s.empty() || s.find_first_not_of("0123456789") != std::string::npos || s.size() > 18)
        bad("seed must be a non-negative integer");
      q.seed = std::strtoull(s.c_str(), nullptr, 10);
    }
    const auto snap = svc_.traffic_snapshot(q);

    // Hide minor roads when zoomed out so the response stays small.
    const RoadType max_class = zoom < 13 ? RoadType::Primary : zoom < 15 ? RoadType::Tertiary : RoadType::Service;
    constexpr std::size_t kMaxFeatures = 6000;
    std::unordered_map<std::uint64_t, EdgeId> chosen;  // one edge per undirected road piece (worst level)
    for (EdgeId id = 0; id < g.num_edges(); ++id) {
      const Edge& e = g.edge(id);
      if (static_cast<int>(e.road) > static_cast<int>(max_class)) continue;
      const NodeId a = g.edge_from(id), b = e.to;
      BBox eb;
      eb.extend(g.pos(a));
      eb.extend(g.pos(b));
      if (!eb.intersects(view)) continue;
      const std::uint64_t key = (static_cast<std::uint64_t>(std::min(a, b)) << 32) | std::max(a, b);
      auto it = chosen.find(key);
      if (it == chosen.end()) chosen.emplace(key, id);
      else if (static_cast<int>(snap->level[id]) > static_cast<int>(snap->level[it->second])) it->second = id;
    }
    std::vector<EdgeId> ids;
    for (const auto& kv : chosen) ids.push_back(kv.second);
    std::sort(ids.begin(), ids.end());
    const bool truncated = ids.size() > kMaxFeatures;
    if (truncated) ids.resize(kMaxFeatures);

    JsonWriter j;
    j.begin_object();
    j.field("type", "FeatureCollection");
    j.key("traffic");
    TrafficInfo info;
    info.applied = true;
    info.source = snap->source;
    info.scenario = to_string(snap->scenario);
    info.seed = snap->seed;
    info.label = snap->label;
    write_traffic_info(j, info);
    j.field("truncated", truncated);
    j.key("features").begin_array();
    for (EdgeId id : ids) {
      const Edge& e = g.edge(id);
      j.begin_object();
      j.field("type", "Feature");
      j.key("properties").begin_object();
      j.field("level", to_string(snap->level[id]));
      j.field("speed_factor", snap->speed_factor[id], 2);
      j.field("road_type", to_string(e.road));
      j.field("name", g.edge_name(id));
      j.end_object();
      j.key("geometry").begin_object();
      j.field("type", "LineString");
      j.key("coordinates").begin_array();
      for (const auto& pt : g.edge_geometry(id)) j.coordinate(pt.lon, pt.lat);
      j.end_array().end_object();
      j.end_object();
    }
    j.end_array().end_object();
    return ok(j);
  });
}

}  // namespace mapx

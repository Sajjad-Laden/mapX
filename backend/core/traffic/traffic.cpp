#include "traffic/traffic.hpp"

#include <algorithm>
#include <cmath>

namespace mapx {

const char* to_string(Scenario s) {
  switch (s) {
    case Scenario::FreeFlow: return "free_flow";
    case Scenario::Normal: return "normal";
    case Scenario::Peak: return "peak";
  }
  return "normal";
}

bool parse_scenario(const std::string& s, Scenario& out) {
  if (s == "free_flow") out = Scenario::FreeFlow;
  else if (s == "normal") out = Scenario::Normal;
  else if (s == "peak") out = Scenario::Peak;
  else return false;
  return true;
}

TrafficConfig TrafficConfig::from_kv(const KvConfig& kv) {
  TrafficConfig c;
  c.speed_factor[0] = kv.get_double("factor.low", c.speed_factor[0]);
  c.speed_factor[1] = kv.get_double("factor.medium", c.speed_factor[1]);
  c.speed_factor[2] = kv.get_double("factor.high", c.speed_factor[2]);
  for (double& f : c.speed_factor) f = std::min(1.0, std::max(0.05, f));
  c.normal_medium = kv.get_double("normal.medium", c.normal_medium);
  c.normal_high = kv.get_double("normal.high", c.normal_high);
  c.peak_medium = kv.get_double("peak.medium", c.peak_medium);
  c.peak_high = kv.get_double("peak.high", c.peak_high);
  c.hotspots = kv.get_int("hotspots", c.hotspots);
  c.hotspot_radius_m = kv.get_double("hotspot_radius_m", c.hotspot_radius_m);
  c.hotspot_boost = kv.get_double("hotspot_boost", c.hotspot_boost);
  for (int i = 0; i < static_cast<int>(RoadType::Count); ++i) {
    const std::string key = std::string("sensitivity.") + to_string(static_cast<RoadType>(i));
    c.road_sensitivity[i] = kv.get_double(key, c.road_sensitivity[i]);
  }
  return c;
}

namespace {

// splitmix64: tiny, fast, identical on every platform (unlike std::uniform_real_distribution).
std::uint64_t splitmix64(std::uint64_t x) {
  x += 0x9E3779B97F4A7C15ULL;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
  return x ^ (x >> 31);
}
double unit01(std::uint64_t h) { return static_cast<double>(h >> 11) * (1.0 / 9007199254740992.0); }

}  // namespace

std::string SimulatedTrafficProvider::description() const {
  return "Seeded traffic simulation (not real-time data)";
}

std::shared_ptr<const TrafficSnapshot> SimulatedTrafficProvider::snapshot(const TrafficQuery& q) const {
  auto snap = std::make_shared<TrafficSnapshot>();
  snap->source = TrafficSource::Simulated;
  snap->scenario = q.scenario;
  snap->seed = q.seed;
  snap->label = std::string("Simulated traffic (") + to_string(q.scenario) + ", seed " +
                std::to_string(q.seed) + ") - not real-time data";
  const std::size_t m = g_.num_edges();
  snap->level.assign(m, TrafficLevel::Low);
  snap->speed_factor.assign(m, cfg_.speed_factor[0]);
  if (q.scenario == Scenario::FreeFlow || m == 0 || g_.num_nodes() == 0) return snap;

  std::vector<LatLon> centers;
  for (int k = 0; k < cfg_.hotspots; ++k) {
    const auto idx = splitmix64(q.seed * 1315423911ULL + static_cast<std::uint64_t>(k) + 7) % g_.num_nodes();
    centers.push_back(g_.pos(static_cast<NodeId>(idx)));
  }
  const double base_med = q.scenario == Scenario::Peak ? cfg_.peak_medium : cfg_.normal_medium;
  const double base_high = q.scenario == Scenario::Peak ? cfg_.peak_high : cfg_.normal_high;

  for (EdgeId id = 0; id < m; ++id) {
    const Edge& e = g_.edge(id);
    const LatLon a = g_.pos(g_.edge_from(id)), b = g_.pos(e.to);
    const LatLon mid{(a.lat + b.lat) / 2.0, (a.lon + b.lon) / 2.0};
    double boost = 0;
    for (const auto& c : centers) {
      const double d = haversine_m(mid, c) / cfg_.hotspot_radius_m;
      boost = std::max(boost, cfg_.hotspot_boost * std::exp(-d * d));
    }
    const double sens = cfg_.road_sensitivity[static_cast<int>(e.road)];
    const double p_high = std::min(0.9, (base_high + boost) * sens);
    const double p_med = std::min(0.95 - p_high, (base_med + 0.5 * boost) * sens);
    const double u = unit01(splitmix64(q.seed ^ (static_cast<std::uint64_t>(id) * 0xD1B54A32D192ED03ULL)));
    TrafficLevel lv = TrafficLevel::Low;
    if (u < p_high) lv = TrafficLevel::High;
    else if (u < p_high + p_med) lv = TrafficLevel::Medium;
    snap->level[id] = lv;
    snap->speed_factor[id] = cfg_.speed_factor[static_cast<int>(lv)];
  }
  return snap;
}

std::string LiveTrafficProvider::description() const {
  return "Live traffic is not enabled in this build (see docs/traffic.md)";
}
std::shared_ptr<const TrafficSnapshot> LiveTrafficProvider::snapshot(const TrafficQuery&) const {
  throw ApiError(501, "live_traffic_unavailable", description());
}

double travel_time_seconds(double length_m, double base_speed_kph, double speed_factor) {
  const double kph = std::max(1.0, base_speed_kph * speed_factor);
  return (length_m / 1000.0) / kph * 3600.0;  // = (km / kmh) * 60 minutes, expressed in seconds
}

Weights distance_weights(const Graph& g) {
  Weights w(g.num_edges());
  for (EdgeId id = 0; id < g.num_edges(); ++id) w[id] = g.edge(id).length_m;
  return w;
}

Weights time_weights(const Graph& g, const TrafficSnapshot* snapshot) {
  Weights w(g.num_edges());
  for (EdgeId id = 0; id < g.num_edges(); ++id) {
    const Edge& e = g.edge(id);
    w[id] = travel_time_seconds(e.length_m, e.base_speed_kph, snapshot ? snapshot->speed_factor[id] : 1.0);
  }
  return w;
}

}  // namespace mapx

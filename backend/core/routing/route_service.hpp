// RouteService: snapping, traffic-aware weights, route computation, alternatives,
// turn-by-turn steps and algorithm comparison. Thread-safe for concurrent queries.
#pragma once
#include <map>
#include <memory>
#include <mutex>
#include <utility>

#include "geographic/geo.hpp"
#include "routing/gazetteer.hpp"
#include "routing/route_models.hpp"

namespace mapx {

struct ServiceConfig {
  double max_snap_m = 500;          // reject points farther than this from any road node
  int max_alternatives = 3;
  double alt_penalty = 1.5;         // weight multiplier for edges of routes already found
  double alt_max_stretch = 1.6;     // alternative may cost at most this x the best route
  double alt_max_overlap = 0.8;     // ... and share less than this fraction of its length
  double bellman_ford_budget_ms = 5000;
  Scenario default_scenario = Scenario::Normal;
  std::uint64_t default_seed = 42;
};

class RouteService {
 public:
  RouteService(std::shared_ptr<const Graph> graph, std::shared_ptr<const TrafficProvider> provider,
               ServiceConfig cfg = {});

  const Graph& graph() const { return *graph_; }
  const ServiceConfig& config() const { return cfg_; }
  const TrafficProvider& provider() const { return *provider_; }

  SnapResult snap(const LatLon& p) const;                       // throws ApiError (400/422)
  RouteResponse route(const RouteRequest& req) const;           // throws ApiError (400/404/422/501)
  CompareResponse compare(const RouteRequest& req) const;
  std::vector<PlaceHit> search_places(const std::string& q, std::size_t limit) const {
    return gazetteer_.search(q, limit);
  }
  std::shared_ptr<const TrafficSnapshot> traffic_snapshot(const TrafficQuery& q) const;

 private:
  struct WeightSet {
    Weights w;
    double cost_per_meter = 0;  // admissible A* scale for these weights
  };
  struct TrafficContext {
    std::shared_ptr<const TrafficSnapshot> snapshot;
    WeightSet time;
  };
  std::shared_ptr<const TrafficContext> context(const TrafficQuery& q) const;
  PathResult run(Algorithm a, const WeightSet& ws, NodeId s, NodeId t) const;
  RouteResult describe(const PathResult& path, const std::string& id, const std::string& kind,
                       Metric metric, Algorithm algo, const TrafficSnapshot* snap) const;
  void validate(const RouteRequest& req) const;

  std::shared_ptr<const Graph> graph_;
  std::shared_ptr<const TrafficProvider> provider_;
  ServiceConfig cfg_;
  SpatialGrid grid_;
  Gazetteer gazetteer_;
  WeightSet distance_;
  WeightSet time_free_;
  mutable std::mutex mu_;
  mutable std::map<std::pair<int, std::uint64_t>, std::shared_ptr<const TrafficContext>> cache_;
  mutable std::vector<std::pair<int, std::uint64_t>> cache_order_;
};

}  // namespace mapx

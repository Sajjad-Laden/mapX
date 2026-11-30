// Request / response models of the routing service (independent of HTTP and JSON).
#pragma once
#include <string>
#include <vector>

#include "algorithms/shortest_path.hpp"
#include "traffic/traffic.hpp"

namespace mapx {

enum class RouteMode : std::uint8_t { Shortest, Fastest, Both };

struct RouteRequest {
  LatLon origin, destination;
  RouteMode mode = RouteMode::Both;
  bool algorithm_auto = true;            // auto: Dijkstra for distance, A* for time
  Algorithm algorithm = Algorithm::Dijkstra;
  int alternatives = 0;                  // extra routes (penalty method)
  bool use_traffic = true;
  TrafficQuery traffic;
};

struct SnapResult {
  NodeId node = kNoNode;
  LatLon requested, snapped;
  double offset_m = 0;
};

struct RouteStep {
  std::string maneuver;        // depart | continue | slight_left | left | sharp_left | ... | arrive
  std::string road;            // empty = unnamed
  RoadType road_type = RoadType::Residential;
  double distance_m = 0;
  double duration_s = 0;
  TrafficLevel traffic = TrafficLevel::Low;
};

struct RouteResult {
  std::string id;              // shortest | fastest | alt1 | alt2 ...
  std::string kind;            // shortest | fastest | alternative
  std::string same_as;         // non-empty if the edge sequence equals another route
  Metric metric = Metric::Distance;
  Algorithm algorithm = Algorithm::Dijkstra;
  double distance_m = 0;
  double duration_s = 0;       // with the traffic snapshot (if enabled)
  double duration_free_s = 0;  // free-flow
  std::size_t segments = 0;
  std::string traffic_condition;   // low | medium | high | not_applied
  double mean_speed_factor = 1.0;
  std::vector<LatLon> geometry;
  std::vector<RouteStep> steps;
  std::vector<EdgeId> edges;
  SearchStats stats;
};

struct TrafficInfo {
  bool applied = false;
  TrafficSource source = TrafficSource::Simulated;
  std::string scenario;
  std::uint64_t seed = 0;
  std::string label;
};

struct RouteResponse {
  SnapResult origin, destination;
  TrafficInfo traffic;
  std::vector<RouteResult> routes;
};

struct CompareRow {
  Metric metric;
  Algorithm algorithm;
  bool found = false;
  double cost = 0;
  SearchStats stats;
};
struct CompareResponse {
  SnapResult origin, destination;
  TrafficInfo traffic;
  std::vector<CompareRow> rows;
  bool costs_agree = true;
};

struct PlaceHit {
  std::string name;
  std::string kind;
  LatLon pos;
};

}  // namespace mapx

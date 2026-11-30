#include "models/types.hpp"

namespace mapx {

const char* to_string(RoadType v) {
  switch (v) {
    case RoadType::Motorway: return "motorway";
    case RoadType::Trunk: return "trunk";
    case RoadType::Primary: return "primary";
    case RoadType::Secondary: return "secondary";
    case RoadType::Tertiary: return "tertiary";
    case RoadType::Unclassified: return "unclassified";
    case RoadType::Residential: return "residential";
    case RoadType::LivingStreet: return "living_street";
    case RoadType::Service: return "service";
    default: return "unknown";
  }
}
const char* to_string(TrafficLevel v) {
  switch (v) {
    case TrafficLevel::Low: return "low";
    case TrafficLevel::Medium: return "medium";
    case TrafficLevel::High: return "high";
  }
  return "low";
}
const char* to_string(TrafficSource v) {
  switch (v) {
    case TrafficSource::Simulated: return "simulated";
    case TrafficSource::Cached: return "cached";
    case TrafficSource::Live: return "live";
  }
  return "simulated";
}
const char* to_string(Metric v) { return v == Metric::Distance ? "distance" : "time"; }
const char* to_string(Algorithm v) {
  switch (v) {
    case Algorithm::Dijkstra: return "dijkstra";
    case Algorithm::AStar: return "astar";
    case Algorithm::BellmanFord: return "bellman_ford";
  }
  return "dijkstra";
}

bool parse_road_type(const std::string& s, RoadType& out) {
  static const struct { const char* name; RoadType type; } kTable[] = {
      {"motorway", RoadType::Motorway},       {"trunk", RoadType::Trunk},
      {"primary", RoadType::Primary},         {"secondary", RoadType::Secondary},
      {"tertiary", RoadType::Tertiary},       {"unclassified", RoadType::Unclassified},
      {"residential", RoadType::Residential}, {"living_street", RoadType::LivingStreet},
      {"service", RoadType::Service}};
  std::string base = s;
  const std::string link = "_link";
  if (base.size() > link.size() && base.compare(base.size() - link.size(), link.size(), link) == 0)
    base.resize(base.size() - link.size());
  for (const auto& row : kTable) {
    if (base == row.name) { out = row.type; return true; }
  }
  return false;
}

double default_speed_kph(RoadType t) {
  switch (t) {
    case RoadType::Motorway: return 80;
    case RoadType::Trunk: return 60;
    case RoadType::Primary: return 40;
    case RoadType::Secondary: return 35;
    case RoadType::Tertiary: return 30;
    case RoadType::Unclassified: return 25;
    case RoadType::Residential: return 20;
    case RoadType::LivingStreet: return 10;
    case RoadType::Service: return 15;
    default: return 20;
  }
}

}  // namespace mapx

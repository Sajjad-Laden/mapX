// Traffic model. Providers produce an immutable TrafficSnapshot (a level and a speed
// factor for every edge). The snapshot always says where its data came from, so the
// UI can never present simulated data as live data.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "algorithms/shortest_path.hpp"
#include "graph/graph.hpp"
#include "utils/kv_config.hpp"

namespace mapx {

enum class Scenario : std::uint8_t { FreeFlow, Normal, Peak };
const char* to_string(Scenario s);
bool parse_scenario(const std::string& s, Scenario& out);

struct TrafficConfig {
  // Multiplier applied to an edge's base speed for each traffic level (low, medium, high).
  double speed_factor[3] = {1.0, 0.6, 0.3};
  // Probability that an edge is medium / high congested, per scenario.
  double normal_medium = 0.18, normal_high = 0.05;
  double peak_medium = 0.30, peak_high = 0.15;
  // Spatially correlated congestion around random hot-spots.
  int hotspots = 6;
  double hotspot_radius_m = 1200;
  double hotspot_boost = 0.45;
  // Larger roads congest more often than small streets (assumption, see docs/traffic.md).
  double road_sensitivity[static_cast<int>(RoadType::Count)] = {0.6, 1.0, 1.2, 1.2, 1.0, 0.8, 0.6, 0.3, 0.4};

  static TrafficConfig from_kv(const KvConfig& kv);
};

struct TrafficQuery {
  Scenario scenario = Scenario::Normal;
  std::uint64_t seed = 42;
};

struct TrafficSnapshot {
  TrafficSource source = TrafficSource::Simulated;
  Scenario scenario = Scenario::Normal;
  std::uint64_t seed = 0;
  std::string label;                    // human-readable, shown in the UI
  std::vector<TrafficLevel> level;      // per EdgeId
  std::vector<double> speed_factor;     // per EdgeId, in (0, 1]
};

class TrafficProvider {
 public:
  virtual ~TrafficProvider() = default;
  virtual TrafficSource source() const = 0;
  virtual bool available() const = 0;
  virtual std::string description() const = 0;
  // Throws ApiError if the provider is not available.
  virtual std::shared_ptr<const TrafficSnapshot> snapshot(const TrafficQuery& q) const = 0;
};

// Deterministic, seeded simulation. Same graph + config + seed => identical snapshot on every platform.
class SimulatedTrafficProvider : public TrafficProvider {
 public:
  SimulatedTrafficProvider(const Graph& g, TrafficConfig cfg) : g_(g), cfg_(cfg) {}
  TrafficSource source() const override { return TrafficSource::Simulated; }
  bool available() const override { return true; }
  std::string description() const override;
  std::shared_ptr<const TrafficSnapshot> snapshot(const TrafficQuery& q) const override;
 private:
  const Graph& g_;
  TrafficConfig cfg_;
};

// Placeholder for a real-time provider. Deliberately unavailable: see docs/traffic.md for the
// licensing constraints that apply before any third-party traffic data is used.
class LiveTrafficProvider : public TrafficProvider {
 public:
  TrafficSource source() const override { return TrafficSource::Live; }
  bool available() const override { return false; }
  std::string description() const override;
  std::shared_ptr<const TrafficSnapshot> snapshot(const TrafficQuery&) const override;
};

// Edge weights. `snapshot == nullptr` means free-flow (base speeds).
Weights distance_weights(const Graph& g);                                    // metres
Weights time_weights(const Graph& g, const TrafficSnapshot* snapshot);       // seconds
// travel time (minutes) = distance_km / speed_kmh * 60, speed = base * traffic factor
double travel_time_seconds(double length_m, double base_speed_kph, double speed_factor);

}  // namespace mapx

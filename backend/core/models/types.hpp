// Shared basic types and enums for MapX.
#pragma once
#include <cstdint>
#include <stdexcept>
#include <string>

namespace mapx {

using NodeId = std::uint32_t;
using EdgeId = std::uint32_t;
inline constexpr NodeId kNoNode = 0xFFFFFFFFu;
inline constexpr EdgeId kNoEdge = 0xFFFFFFFFu;
inline constexpr std::uint32_t kNoGeom = 0xFFFFFFFFu;

struct LatLon {
  double lat = 0.0;
  double lon = 0.0;
};

enum class RoadType : std::uint8_t {
  Motorway, Trunk, Primary, Secondary, Tertiary,
  Unclassified, Residential, LivingStreet, Service,
  Count
};
enum class TrafficLevel : std::uint8_t { Low = 0, Medium = 1, High = 2 };
enum class TrafficSource : std::uint8_t { Simulated, Cached, Live };
enum class Metric : std::uint8_t { Distance, Time };
enum class Algorithm : std::uint8_t { Dijkstra, AStar, BellmanFord };

const char* to_string(RoadType v);
const char* to_string(TrafficLevel v);
const char* to_string(TrafficSource v);
const char* to_string(Metric v);
const char* to_string(Algorithm v);

// Maps an OSM highway value ("residential", "primary_link", ...) to a RoadType.
bool parse_road_type(const std::string& osm_highway, RoadType& out);
// Fallback speed assumptions (km/h). These are ASSUMPTIONS, not measurements.
double default_speed_kph(RoadType t);

// Error type carrying an HTTP-like status and a stable machine-readable code.
class ApiError : public std::runtime_error {
 public:
  ApiError(int status, std::string code, const std::string& message)
      : std::runtime_error(message), status_(status), code_(std::move(code)) {}
  int status() const { return status_; }
  const std::string& code() const { return code_; }
 private:
  int status_;
  std::string code_;
};

}  // namespace mapx

// Geodesy helpers and a uniform-grid spatial index for nearest-node snapping.
#pragma once
#include <unordered_map>
#include <vector>

#include "models/types.hpp"

namespace mapx {

inline constexpr double kEarthRadiusM = 6371008.8;

double haversine_m(const LatLon& a, const LatLon& b);
double bearing_deg(const LatLon& a, const LatLon& b);          // 0..360, clockwise from north
double signed_angle_diff_deg(double from_deg, double to_deg);  // result in (-180, 180]

struct BBox {
  double min_lat = 90, min_lon = 180, max_lat = -90, max_lon = -180;
  bool valid() const { return min_lat <= max_lat && min_lon <= max_lon; }
  void extend(const LatLon& p);
  bool contains(const LatLon& p) const;
  bool intersects(const BBox& o) const;
};

// Uniform grid over (equirectangular-projected) points. Ring search with an
// exact stopping rule gives the true nearest point within max_m.
class SpatialGrid {
 public:
  struct Hit {
    NodeId id = kNoNode;
    double dist_m = 0;
  };
  SpatialGrid() = default;
  explicit SpatialGrid(const std::vector<LatLon>& points, double cell_m = 150.0);
  // Returns id==kNoNode when no point lies within max_m.
  Hit nearest(const LatLon& p, double max_m) const;

 private:
  long long cell_x(double lon) const;
  long long cell_y(double lat) const;
  static std::uint64_t key(long long ix, long long iy);
  std::vector<LatLon> owned_;
  double lat0_ = 0, lon0_ = 0, sx_ = 1, sy_ = 1, cell_m_ = 150;
  std::unordered_map<std::uint64_t, std::vector<NodeId>> cells_;
};

}  // namespace mapx

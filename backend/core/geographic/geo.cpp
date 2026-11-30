#include "geographic/geo.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace mapx {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double deg2rad(double d) { return d * kPi / 180.0; }
constexpr double kMetersPerDegree = kEarthRadiusM * kPi / 180.0;
}  // namespace

double haversine_m(const LatLon& a, const LatLon& b) {
  const double p1 = deg2rad(a.lat), p2 = deg2rad(b.lat);
  const double dphi = p2 - p1, dl = deg2rad(b.lon - a.lon);
  const double s = std::sin(dphi / 2), t = std::sin(dl / 2);
  const double h = s * s + std::cos(p1) * std::cos(p2) * t * t;
  return 2.0 * kEarthRadiusM * std::asin(std::min(1.0, std::sqrt(h)));
}

double bearing_deg(const LatLon& a, const LatLon& b) {
  const double p1 = deg2rad(a.lat), p2 = deg2rad(b.lat), dl = deg2rad(b.lon - a.lon);
  const double y = std::sin(dl) * std::cos(p2);
  const double x = std::cos(p1) * std::sin(p2) - std::sin(p1) * std::cos(p2) * std::cos(dl);
  double deg = std::atan2(y, x) * 180.0 / kPi;
  return deg < 0 ? deg + 360.0 : deg;
}

double signed_angle_diff_deg(double from, double to) {
  double d = std::fmod(to - from, 360.0);
  if (d > 180.0) d -= 360.0;
  if (d <= -180.0) d += 360.0;
  return d;
}

void BBox::extend(const LatLon& p) {
  min_lat = std::min(min_lat, p.lat); max_lat = std::max(max_lat, p.lat);
  min_lon = std::min(min_lon, p.lon); max_lon = std::max(max_lon, p.lon);
}
bool BBox::contains(const LatLon& p) const {
  return p.lat >= min_lat && p.lat <= max_lat && p.lon >= min_lon && p.lon <= max_lon;
}
bool BBox::intersects(const BBox& o) const {
  return !(o.min_lat > max_lat || o.max_lat < min_lat || o.min_lon > max_lon || o.max_lon < min_lon);
}

SpatialGrid::SpatialGrid(const std::vector<LatLon>& points, double cell_m)
    : owned_(points), cell_m_(cell_m) {
  if (owned_.empty()) return;
  BBox bb;
  for (const auto& p : owned_) bb.extend(p);
  lat0_ = bb.min_lat;
  lon0_ = bb.min_lon;
  const double mid_lat = (bb.min_lat + bb.max_lat) / 2.0;
  sy_ = kMetersPerDegree;
  sx_ = kMetersPerDegree * std::max(0.05, std::cos(deg2rad(mid_lat)));
  for (NodeId i = 0; i < owned_.size(); ++i)
    cells_[key(cell_x(owned_[i].lon), cell_y(owned_[i].lat))].push_back(i);
}

long long SpatialGrid::cell_x(double lon) const {
  return static_cast<long long>(std::floor((lon - lon0_) * sx_ / cell_m_));
}
long long SpatialGrid::cell_y(double lat) const {
  return static_cast<long long>(std::floor((lat - lat0_) * sy_ / cell_m_));
}
std::uint64_t SpatialGrid::key(long long ix, long long iy) {
  return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(ix)) << 32) |
         static_cast<std::uint64_t>(static_cast<std::uint32_t>(iy));
}

SpatialGrid::Hit SpatialGrid::nearest(const LatLon& p, double max_m) const {
  Hit best;
  best.dist_m = max_m;
  if (owned_.empty()) return best;
  const long long cx = cell_x(p.lon), cy = cell_y(p.lat);
  const long long max_ring = std::min<long long>(400, static_cast<long long>(max_m / cell_m_) + 2);
  for (long long r = 0; r <= max_ring; ++r) {
    for (long long dx = -r; dx <= r; ++dx) {
      for (long long dy = -r; dy <= r; ++dy) {
        if (std::max(std::llabs(dx), std::llabs(dy)) != r) continue;
        auto it = cells_.find(key(cx + dx, cy + dy));
        if (it == cells_.end()) continue;
        for (NodeId id : it->second) {
          const double d = haversine_m(p, owned_[id]);
          if (d <= best.dist_m) { best.dist_m = d; best.id = id; }
        }
      }
    }
    // Cells in ring r+1 are at least r*cell_m away from p, so we can stop early.
    if (best.id != kNoNode && best.dist_m <= static_cast<double>(r) * cell_m_) break;
  }
  return best;
}

}  // namespace mapx

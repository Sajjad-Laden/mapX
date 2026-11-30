#include <limits>
#include <vector>

#include "geographic/geo.hpp"
#include "generate_graphs.hpp"
#include "testing.hpp"

using namespace mapx;

TEST(haversine_and_bearing_basics) {
  const LatLon a{23.78, 90.40}, b{23.79, 90.40};
  CHECK_NEAR(haversine_m(a, b), 1111.95, 1.0);   // 0.01 degree of latitude ~ 1.112 km
  CHECK_NEAR(haversine_m(a, a), 0.0, 1e-9);
  CHECK_NEAR(bearing_deg(a, b), 0.0, 1e-6);       // due north
  CHECK_NEAR(bearing_deg(b, a), 180.0, 1e-6);
  CHECK_NEAR(signed_angle_diff_deg(350, 10), 20.0, 1e-9);
  CHECK_NEAR(signed_angle_diff_deg(10, 350), -20.0, 1e-9);
}

TEST(snapping_matches_brute_force) {
  Rng rng(21);
  std::vector<LatLon> pts;
  for (int i = 0; i < 2000; ++i) pts.push_back({23.70 + rng.uniform(0, 0.1), 90.35 + rng.uniform(0, 0.1)});
  const SpatialGrid grid(pts, 150.0);
  for (int q = 0; q < 300; ++q) {
    const LatLon p{23.69 + rng.uniform(0, 0.12), 90.34 + rng.uniform(0, 0.12)};
    double best = std::numeric_limits<double>::infinity();
    NodeId best_id = kNoNode;
    for (NodeId i = 0; i < pts.size(); ++i) {
      const double d = haversine_m(p, pts[i]);
      if (d < best) { best = d; best_id = i; }
    }
    const auto hit = grid.nearest(p, 100000.0);
    CHECK_EQ(hit.id, best_id);
    CHECK_NEAR(hit.dist_m, best, 1e-6);
  }
}

TEST(snapping_rejects_points_that_are_too_far) {
  const std::vector<LatLon> pts{{23.78, 90.40}, {23.79, 90.41}};
  const SpatialGrid grid(pts, 150.0);
  CHECK(grid.nearest({23.78, 90.4002}, 500).id == 0);
  CHECK(grid.nearest({24.50, 91.00}, 500).id == kNoNode);
  CHECK(SpatialGrid().nearest({23.78, 90.40}, 500).id == kNoNode);  // empty grid
}

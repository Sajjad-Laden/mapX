#include <cmath>
#include <memory>

#include "graph/sample_graph.hpp"
#include "routing/route_service.hpp"
#include "testing.hpp"

using namespace mapx;

namespace {
struct Fixture {
  std::shared_ptr<const Graph> graph = std::make_shared<Graph>(build_sample_graph());
  std::shared_ptr<const TrafficProvider> provider =
      std::make_shared<SimulatedTrafficProvider>(*graph, TrafficConfig{});
  RouteService svc{graph, provider};
  LatLon at(int col, int row) const { return graph->pos(sample_node(col, row)); }
  RouteRequest request(int c1, int r1, int c2, int r2) const {
    RouteRequest rq;
    rq.origin = at(c1, r1);
    rq.destination = at(c2, r2);
    rq.traffic = {Scenario::Peak, 5};
    return rq;
  }
};
}  // namespace

TEST(route_returns_shortest_and_fastest_with_consistent_metrics) {
  Fixture f;
  const auto resp = f.svc.route(f.request(0, 0, 7, 7));
  CHECK_EQ(resp.routes.size(), 2u);
  const auto& sh = resp.routes[0];
  const auto& fa = resp.routes[1];
  CHECK(sh.id == "shortest" && fa.id == "fastest");
  CHECK(sh.algorithm == Algorithm::Dijkstra && fa.algorithm == Algorithm::AStar);
  CHECK(sh.distance_m <= fa.distance_m + 1e-6);   // shortest minimises distance
  CHECK(fa.duration_s <= sh.duration_s + 1e-6);   // fastest minimises time under the same traffic
  CHECK(resp.traffic.applied && resp.traffic.source == TrafficSource::Simulated);
  CHECK(resp.traffic.label.find("not real-time") != std::string::npos);
  CHECK(sh.geometry.size() >= 2);
}

TEST(route_steps_add_up_and_end_with_arrive) {
  Fixture f;
  const auto resp = f.svc.route(f.request(0, 0, 7, 7));
  for (const auto& r : resp.routes) {
    double d = 0, t = 0;
    for (const auto& s : r.steps) { d += s.distance_m; t += s.duration_s; }
    CHECK_NEAR(d, r.distance_m, 1e-6);
    CHECK_NEAR(t, r.duration_s, 1e-6);
    CHECK(r.steps.front().maneuver == "depart");
    CHECK(r.steps.back().maneuver == "arrive");
  }
}

TEST(route_geometry_follows_graph_polylines) {
  Fixture f;
  const auto resp = f.svc.route(f.request(0, 5, 7, 5));
  const auto& r = resp.routes[0];
  CHECK(std::fabs(r.geometry.front().lat - f.at(0, 5).lat) < 1e-9);
  CHECK(std::fabs(r.geometry.back().lat - f.at(7, 5).lat) < 1e-9);
  double len = 0;
  for (std::size_t i = 1; i < r.geometry.size(); ++i) len += haversine_m(r.geometry[i - 1], r.geometry[i]);
  CHECK_NEAR(len, r.distance_m, 0.5);  // polyline length equals the reported distance
}

TEST(invalid_locations_are_rejected_with_clear_errors) {
  Fixture f;
  RouteRequest rq = f.request(0, 0, 7, 7);
  rq.origin = {95.0, 90.4};
  CHECK_API_ERROR(f.svc.route(rq), 400);
  rq.origin = {std::nan(""), 90.4};
  CHECK_API_ERROR(f.svc.route(rq), 400);
  rq.origin = {0.0, 0.0};  // valid coordinates, but nowhere near the loaded roads
  CHECK_API_ERROR(f.svc.route(rq), 422);
  rq = f.request(3, 3, 3, 3);
  CHECK_API_ERROR(f.svc.route(rq), 422);  // same location
  rq = f.request(0, 0, 7, 7);
  rq.alternatives = 99;
  CHECK_API_ERROR(f.svc.route(rq), 400);
}

TEST(alternatives_are_distinct_and_not_absurdly_long) {
  Fixture f;
  RouteRequest rq = f.request(0, 0, 7, 7);
  rq.alternatives = 2;
  const auto resp = f.svc.route(rq);
  CHECK(resp.routes.size() >= 3);  // shortest, fastest and at least one alternative
  const auto& fastest = resp.routes[1];
  for (std::size_t i = 2; i < resp.routes.size(); ++i) {
    CHECK(resp.routes[i].kind == "alternative");
    CHECK(resp.routes[i].edges != fastest.edges);
    CHECK(resp.routes[i].duration_s <= 1.6 * fastest.duration_s + 1e-6);
  }
}

TEST(explicit_algorithm_choice_gives_same_optimal_cost) {
  Fixture f;
  RouteRequest rq = f.request(0, 0, 7, 7);
  rq.mode = RouteMode::Fastest;
  rq.algorithm_auto = false;
  double ref = -1;
  for (Algorithm a : {Algorithm::Dijkstra, Algorithm::AStar, Algorithm::BellmanFord}) {
    rq.algorithm = a;
    const auto r = f.svc.route(rq).routes[0];
    CHECK(r.algorithm == a);
    if (ref < 0) ref = r.duration_s;
    CHECK_NEAR(r.duration_s, ref, 1e-6);
  }
}

TEST(traffic_can_be_switched_off) {
  Fixture f;
  RouteRequest rq = f.request(0, 0, 7, 7);
  rq.use_traffic = false;
  auto resp = f.svc.route(rq);
  CHECK(!resp.traffic.applied);
  CHECK(resp.routes[0].traffic_condition == "not_applied");
  CHECK_NEAR(resp.routes[1].duration_s, resp.routes[1].duration_free_s, 1e-9);
  rq.use_traffic = true;
  rq.traffic = {Scenario::FreeFlow, 1};
  resp = f.svc.route(rq);
  CHECK_NEAR(resp.routes[1].duration_s, resp.routes[1].duration_free_s, 1e-9);
}

TEST(compare_runs_three_algorithms_for_both_metrics_and_they_agree) {
  Fixture f;
  const auto cmp = f.svc.compare(f.request(0, 0, 7, 7));
  CHECK_EQ(cmp.rows.size(), 6u);
  CHECK(cmp.costs_agree);
  for (const auto& row : cmp.rows) CHECK(row.found);
}

TEST(place_search_is_prefix_based_and_case_insensitive) {
  Fixture f;
  const auto hits = f.svc.search_places("SAMPLE pl", 8);
  CHECK(hits.size() >= 4);
  CHECK(hits.front().kind == "place");
  CHECK(f.svc.search_places("zzzzqqq", 8).empty());
  CHECK(f.svc.search_places("   ", 8).empty());
  const auto roads = f.svc.search_places("ring ro", 5);
  CHECK(!roads.empty() && roads.front().name == "Sample Ring Road");
}

#include <algorithm>
#include <memory>

#include "algorithms/shortest_path.hpp"
#include "graph/sample_graph.hpp"
#include "generate_graphs.hpp"
#include "testing.hpp"
#include "traffic/traffic.hpp"

using namespace mapx;

namespace {
std::size_t count_level(const TrafficSnapshot& s, TrafficLevel l) {
  return static_cast<std::size_t>(std::count(s.level.begin(), s.level.end(), l));
}
}  // namespace

TEST(travel_time_formula_matches_spec) {
  // Travel Time (min) = (km / km/h) * 60  ->  1 km at 60 km/h = 1 minute = 60 s
  CHECK_NEAR(travel_time_seconds(1000, 60, 1.0), 60.0, 1e-9);
  CHECK_NEAR(travel_time_seconds(1000, 60, 0.5), 120.0, 1e-9);
  CHECK_NEAR(travel_time_seconds(500, 30, 1.0), 60.0, 1e-9);
}

TEST(simulated_traffic_is_deterministic_and_labelled) {
  const Graph g = generate_graph(GraphFamily::RoadLike, 900, 3);
  SimulatedTrafficProvider p(g, TrafficConfig{});
  const auto a = p.snapshot({Scenario::Peak, 7}), b = p.snapshot({Scenario::Peak, 7});
  const auto c = p.snapshot({Scenario::Peak, 8});
  CHECK(a->level == b->level);
  CHECK(a->level != c->level);
  CHECK(a->source == TrafficSource::Simulated);
  CHECK(a->label.find("not real-time") != std::string::npos);
  CHECK_EQ(a->level.size(), g.num_edges());
}

TEST(free_flow_has_no_congestion_and_peak_has_more_than_normal) {
  const Graph g = generate_graph(GraphFamily::RoadLike, 1600, 5);
  SimulatedTrafficProvider p(g, TrafficConfig{});
  const auto ff = p.snapshot({Scenario::FreeFlow, 1});
  CHECK_EQ(count_level(*ff, TrafficLevel::Low), g.num_edges());
  const auto normal = p.snapshot({Scenario::Normal, 1}), peak = p.snapshot({Scenario::Peak, 1});
  CHECK(count_level(*peak, TrafficLevel::High) > count_level(*normal, TrafficLevel::High));
  CHECK(count_level(*normal, TrafficLevel::Medium) > 0);
}

TEST(traffic_factors_follow_configuration) {
  const auto kv = KvConfig::parse("factor.low=1.0\nfactor.medium=0.5\nfactor.high=0.25 # comment\n");
  const TrafficConfig cfg = TrafficConfig::from_kv(kv);
  CHECK_NEAR(cfg.speed_factor[1], 0.5, 1e-12);
  CHECK_NEAR(cfg.speed_factor[2], 0.25, 1e-12);
  const Graph g = build_sample_graph();
  SimulatedTrafficProvider p(g, cfg);
  const auto s = p.snapshot({Scenario::Peak, 3});
  for (EdgeId e = 0; e < g.num_edges(); ++e)
    CHECK_NEAR(s->speed_factor[e], cfg.speed_factor[static_cast<int>(s->level[e])], 1e-12);
}

TEST(traffic_weights_never_smaller_than_free_flow) {
  const Graph g = build_sample_graph();
  SimulatedTrafficProvider p(g, TrafficConfig{});
  const auto s = p.snapshot({Scenario::Peak, 11});
  const Weights free = time_weights(g, nullptr), busy = time_weights(g, s.get());
  bool any_slower = false;
  for (EdgeId e = 0; e < g.num_edges(); ++e) {
    CHECK(busy[e] >= free[e] - 1e-9);
    any_slower = any_slower || busy[e] > free[e] + 1e-9;
  }
  CHECK(any_slower);
}

TEST(traffic_update_changes_the_fastest_route) {
  const Graph g = build_sample_graph();
  const NodeId s = sample_node(0, 0), t = sample_node(7, 7);
  const Weights free = time_weights(g, nullptr);
  const auto before = dijkstra(g, free, s, t);
  CHECK(before.found);
  // Jam every edge of the current best route.
  TrafficSnapshot jam;
  jam.level.assign(g.num_edges(), TrafficLevel::Low);
  jam.speed_factor.assign(g.num_edges(), 1.0);
  for (EdgeId e : before.edges) { jam.level[e] = TrafficLevel::High; jam.speed_factor[e] = 0.05; }
  const Weights busy = time_weights(g, &jam);
  const auto after = dijkstra(g, busy, s, t);
  CHECK(after.found);
  CHECK(after.edges != before.edges);
  double old_route_cost_now = 0;
  for (EdgeId e : before.edges) old_route_cost_now += busy[e];
  CHECK(after.cost < old_route_cost_now);
}

TEST(live_provider_is_unavailable_and_fails_loudly) {
  LiveTrafficProvider live;
  CHECK(!live.available());
  CHECK_API_ERROR(live.snapshot({Scenario::Normal, 1}), 501);
}

TEST(scenario_parsing) {
  Scenario s;
  CHECK(parse_scenario("peak", s) && s == Scenario::Peak);
  CHECK(parse_scenario("free_flow", s) && s == Scenario::FreeFlow);
  CHECK(!parse_scenario("rush", s));
}

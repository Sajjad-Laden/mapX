#include <memory>
#include <string>

#include "api/handlers.hpp"
#include "api/json_writer.hpp"
#include "graph/sample_graph.hpp"
#include "testing.hpp"

using namespace mapx;

namespace {

struct Api {
  std::shared_ptr<const Graph> graph = std::make_shared<Graph>(build_sample_graph());
  std::shared_ptr<const TrafficProvider> provider =
      std::make_shared<SimulatedTrafficProvider>(*graph, TrafficConfig{});
  RouteService svc{graph, provider};
  ApiHandlers api{svc, "test"};
  Params route_params(int c1, int r1, int c2, int r2) const {
    const LatLon a = graph->pos(sample_node(c1, r1)), b = graph->pos(sample_node(c2, r2));
    return {{"olat", std::to_string(a.lat)}, {"olon", std::to_string(a.lon)},
            {"dlat", std::to_string(b.lat)}, {"dlon", std::to_string(b.lon)}};
  }
};

bool has(const std::string& s, const std::string& needle) { return s.find(needle) != std::string::npos; }

// Cheap structural check: balanced braces/brackets outside strings, no trailing garbage.
bool balanced_json(const std::string& s) {
  int depth = 0;
  bool in_str = false, esc = false;
  for (char c : s) {
    if (in_str) {
      if (esc) esc = false;
      else if (c == '\\') esc = true;
      else if (c == '"') in_str = false;
      continue;
    }
    if (c == '"') in_str = true;
    else if (c == '{' || c == '[') ++depth;
    else if (c == '}' || c == ']') { if (--depth < 0) return false; }
  }
  return depth == 0 && !in_str;
}

}  // namespace

TEST(json_writer_escapes_and_separates) {
  JsonWriter j;
  j.begin_object();
  j.field("a", "he said \"hi\"\n");
  j.key("list").begin_array().value(1).value(2.5, 1).value(true).null().end_array();
  j.field("nan", std::nan(""));
  j.end_object();
  CHECK_EQ(j.str(), std::string("{\"a\":\"he said \\\"hi\\\"\\n\",\"list\":[1,2.5,true,null],\"nan\":null}"));
}

TEST(api_health_and_graph_info) {
  Api a;
  const auto h = a.api.health();
  CHECK_EQ(h.status, 200);
  CHECK(has(h.body, "\"status\":\"ok\"") && has(h.body, "\"synthetic_data\":true"));
  const auto info = a.api.graph_info();
  CHECK_EQ(info.status, 200);
  CHECK(balanced_json(info.body));
  CHECK(has(info.body, "\"synthetic\":true"));
  CHECK(has(info.body, "\"source\":\"live\",\"available\":false"));  // live traffic is advertised as unavailable
}

TEST(api_route_ok_labels_traffic_as_simulated) {
  Api a;
  auto p = a.route_params(0, 0, 7, 7);
  p["scenario"] = "peak";
  p["seed"] = "3";
  p["alternatives"] = "2";
  const auto r = a.api.route(p);
  CHECK_EQ(r.status, 200);
  CHECK(balanced_json(r.body));
  CHECK(has(r.body, "\"source\":\"simulated\""));
  CHECK(has(r.body, "\"is_real_time\":false"));
  CHECK(has(r.body, "\"id\":\"shortest\"") && has(r.body, "\"id\":\"fastest\""));
  CHECK(has(r.body, "\"coordinates\":[["));
  CHECK(has(r.body, "\"maneuver\":\"arrive\""));
}

TEST(api_route_rejects_bad_input_with_json_errors) {
  Api a;
  auto p = a.route_params(0, 0, 7, 7);
  auto q = p; q.erase("dlat");
  auto r = a.api.route(q);
  CHECK_EQ(r.status, 400);
  CHECK(has(r.body, "\"code\":\"bad_request\"") && has(r.body, "dlat"));
  q = p; q["olat"] = "abc";
  CHECK_EQ(a.api.route(q).status, 400);
  q = p; q["olat"] = "95";
  CHECK_EQ(a.api.route(q).status, 400);
  q = p; q["mode"] = "teleport";
  CHECK_EQ(a.api.route(q).status, 400);
  q = p; q["algorithm"] = "magic";
  CHECK_EQ(a.api.route(q).status, 400);
  q = p; q["scenario"] = "rush";
  CHECK_EQ(a.api.route(q).status, 400);
  q = p; q["seed"] = "-1";
  CHECK_EQ(a.api.route(q).status, 400);
  q = p; q["olat"] = "0"; q["olon"] = "0";
  r = a.api.route(q);
  CHECK_EQ(r.status, 422);
  CHECK(has(r.body, "outside_coverage"));
}

TEST(api_compare_snap_places_and_not_found) {
  Api a;
  const auto c = a.api.compare(a.route_params(0, 0, 7, 7));
  CHECK_EQ(c.status, 200);
  CHECK(has(c.body, "\"costs_agree\":true") && has(c.body, "bellman_ford"));
  const LatLon p = a.graph->pos(sample_node(2, 2));
  const auto s = a.api.snap({{"lat", std::to_string(p.lat)}, {"lon", std::to_string(p.lon)}});
  CHECK_EQ(s.status, 200);
  CHECK(has(s.body, "\"node\":" + std::to_string(sample_node(2, 2))));
  CHECK_EQ(a.api.places({{"q", "sample pl"}}).status, 200);
  CHECK(has(a.api.places({{"q", "sample pl"}}).body, "Sample Place"));
  CHECK_EQ(a.api.places({{"q", "s"}}).status, 400);
  CHECK_EQ(a.api.not_found("/api/v1/nope").status, 404);
}

TEST(api_traffic_layer_returns_geojson_and_respects_bbox) {
  Api a;
  const BBox bb = a.graph->bbox();
  Params p{{"minlat", std::to_string(bb.min_lat - 0.001)}, {"minlon", std::to_string(bb.min_lon - 0.001)},
           {"maxlat", std::to_string(bb.max_lat + 0.001)}, {"maxlon", std::to_string(bb.max_lon + 0.001)},
           {"zoom", "16"}, {"scenario", "peak"}, {"seed", "1"}};
  const auto r = a.api.traffic(p);
  CHECK_EQ(r.status, 200);
  CHECK(balanced_json(r.body));
  CHECK(has(r.body, "\"type\":\"FeatureCollection\"") && has(r.body, "\"source\":\"simulated\""));
  CHECK(has(r.body, "\"level\":\""));
  p["minlat"] = "10"; p["maxlat"] = "11"; p["minlon"] = "10"; p["maxlon"] = "11";  // nowhere near the graph
  const auto empty = a.api.traffic(p);
  CHECK(has(empty.body, "\"features\":[]"));
  p["maxlat"] = "5";
  CHECK_EQ(a.api.traffic(p).status, 400);  // inverted box
  p["maxlat"] = "11"; p["seed"] = "abc";
  CHECK_EQ(a.api.traffic(p).status, 400);  // bad seed
}

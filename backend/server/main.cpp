// mapx_server: loads the road graph, serves the REST API (/api/v1/...) and the Leaflet frontend.
#include <algorithm>
#include <csignal>
#include <fstream>
#include <iostream>
#include <memory>
#include <thread>

#include "httplib.h"

#include "api/handlers.hpp"
#include "graph/graph_io.hpp"
#include "graph/sample_graph.hpp"
#include "utils/kv_config.hpp"

namespace {
constexpr const char* kVersion = "0.1.0";
httplib::Server* g_server = nullptr;
void on_signal(int) { if (g_server) g_server->stop(); }

bool file_exists(const std::string& p) { return std::ifstream(p).good(); }

void respond(httplib::Response& res, const mapx::HttpResult& r) {
  res.status = r.status;
  res.set_content(r.body, r.content_type);
  res.set_header("Cache-Control", "no-store");
}
}  // namespace

int main(int argc, char** argv) {
  using namespace mapx;
  for (int i = 1; i < argc; ++i) {
    if (std::string(argv[i]) == "--help") {
      std::cout << "mapx_server (configure with environment variables or a .env file)\n"
                   "  MAPX_HOST (127.0.0.1)  MAPX_PORT / PORT (8080)  MAPX_GRAPH_FILE (data/processed/dhaka.mxg)\n"
                   "  MAPX_FRONTEND_DIR (frontend)  MAPX_CONFIG_DIR (config)\n"
                   "  MAPX_TRAFFIC_SCENARIO (normal)  MAPX_TRAFFIC_SEED (42)  MAPX_MAX_SNAP_M (500)\n";
      return 0;
    }
  }
  load_dotenv(".env");
  const std::string host = env_or("MAPX_HOST", "127.0.0.1");
  const int port = std::stoi(env_or("MAPX_PORT", env_or("PORT", "8080")));
  const std::string graph_file = env_or("MAPX_GRAPH_FILE", "data/processed/dhaka.mxg");
  const std::string frontend_dir = env_or("MAPX_FRONTEND_DIR", "frontend");
  const std::string config_dir = env_or("MAPX_CONFIG_DIR", "config");

  std::shared_ptr<Graph> graph;
  try {
    if (file_exists(graph_file)) {
      graph = std::make_shared<Graph>(load_graph(graph_file));
      std::cout << "Loaded graph " << graph_file << "\n";
    } else {
      graph = std::make_shared<Graph>(build_sample_graph());
      std::cout << "WARNING: " << graph_file << " not found. Serving the SYNTHETIC sample network (not real roads).\n"
                   "         Build real data with scripts/fetch_osm.sh + mapx_import (see README).\n";
    }
  } catch (const std::exception& e) {
    std::cerr << "Cannot load graph: " << e.what() << "\n";
    return 1;
  }
  std::cout << "Graph: " << graph->num_nodes() << " nodes, " << graph->num_edges() << " directed edges"
            << (graph->meta.synthetic ? " [SYNTHETIC]" : "") << "\n";

  const KvConfig svc_kv = KvConfig::load(config_dir + "/service.conf");
  ServiceConfig scfg;
  scfg.max_snap_m = std::stod(env_or("MAPX_MAX_SNAP_M", std::to_string(svc_kv.get_double("max_snap_m", scfg.max_snap_m))));
  scfg.max_alternatives = svc_kv.get_int("max_alternatives", scfg.max_alternatives);
  scfg.alt_penalty = svc_kv.get_double("alt_penalty", scfg.alt_penalty);
  scfg.alt_max_stretch = svc_kv.get_double("alt_max_stretch", scfg.alt_max_stretch);
  scfg.alt_max_overlap = svc_kv.get_double("alt_max_overlap", scfg.alt_max_overlap);
  scfg.bellman_ford_budget_ms = svc_kv.get_double("bellman_ford_budget_ms", scfg.bellman_ford_budget_ms);
  if (!parse_scenario(env_or("MAPX_TRAFFIC_SCENARIO", "normal"), scfg.default_scenario))
    std::cerr << "Unknown MAPX_TRAFFIC_SCENARIO, using 'normal'\n";
  scfg.default_seed = std::stoull(env_or("MAPX_TRAFFIC_SEED", "42"));

  auto provider = std::make_shared<SimulatedTrafficProvider>(
      *graph, TrafficConfig::from_kv(KvConfig::load(config_dir + "/traffic.conf")));
  RouteService service(graph, provider, scfg);
  ApiHandlers api(service, kVersion);

  httplib::Server svr;
  g_server = &svr;
  std::signal(SIGINT, on_signal);
  std::signal(SIGTERM, on_signal);
  const unsigned threads = (std::max)(2u, std::thread::hardware_concurrency());
  svr.new_task_queue = [threads] { return new httplib::ThreadPool(threads); };
  svr.set_read_timeout(10, 0);
  svr.set_write_timeout(10, 0);
  svr.set_default_headers({{"X-Content-Type-Options", "nosniff"}, {"Referrer-Policy", "no-referrer"}});

  auto bind = [&](const char* path, HttpResult (ApiHandlers::*fn)(const Params&) const) {
    svr.Get(path, [&api, fn](const httplib::Request& req, httplib::Response& res) {
      Params p;
      for (const auto& kv : req.params) p[kv.first] = kv.second;
      respond(res, (api.*fn)(p));
    });
  };
  svr.Get("/api/v1/health", [&](const httplib::Request&, httplib::Response& res) { respond(res, api.health()); });
  svr.Get("/api/v1/graph/info", [&](const httplib::Request&, httplib::Response& res) { respond(res, api.graph_info()); });
  bind("/api/v1/snap", &ApiHandlers::snap);
  bind("/api/v1/places", &ApiHandlers::places);
  bind("/api/v1/route", &ApiHandlers::route);
  bind("/api/v1/compare", &ApiHandlers::compare);
  bind("/api/v1/traffic", &ApiHandlers::traffic);
  svr.set_error_handler([&](const httplib::Request& req, httplib::Response& res) {
    if (req.path.rfind("/api/", 0) == 0) respond(res, api.not_found(req.path));
  });
  svr.set_exception_handler([&](const httplib::Request&, httplib::Response& res, std::exception_ptr) {
    respond(res, api.error(500, "internal_error", "unexpected server error"));
  });
  if (!svr.set_mount_point("/", frontend_dir))
    std::cerr << "WARNING: frontend directory '" << frontend_dir << "' not found; only the API is served\n";

  std::cout << "MapX " << kVersion << " listening on http://" << host << ":" << port << "/\n";
  if (!svr.listen(host, port)) {
    std::cerr << "Cannot listen on " << host << ":" << port << " (port in use?)\n";
    return 1;
  }
  return 0;
}

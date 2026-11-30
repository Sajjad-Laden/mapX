// mapx_import: Overpass JSON -> MapX graph file (.mxg)
#include <cstdio>
#include <cstring>
#include <iostream>

#include "graph/graph_io.hpp"
#include "importer/graph_builder.hpp"
#include "importer/overpass_json.hpp"

int main(int argc, char** argv) {
  std::string in, out, speeds = "config/speeds.conf";
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--speeds") == 0 && i + 1 < argc) speeds = argv[++i];
    else if (in.empty()) in = argv[i];
    else if (out.empty()) out = argv[i];
  }
  if (in.empty() || out.empty()) {
    std::cerr << "usage: mapx_import <overpass.json> <output.mxg> [--speeds config/speeds.conf]\n";
    return 2;
  }
  try {
    std::cout << "Reading " << in << " ...\n";
    const mapx::OsmData osm = mapx::parse_overpass_json(in);
    mapx::ImportOptions opt;
    opt.speeds = mapx::KvConfig::load(speeds);
    auto result = mapx::build_graph(osm, opt);
    std::cout << result.report.to_text();
    if (result.graph.num_nodes() == 0) {
      std::cerr << "ERROR: no drivable roads found. Check the bounding box and the Overpass query.\n";
      return 1;
    }
    mapx::save_graph(result.graph, out);
    std::cout << "Wrote " << out << "\n";
  } catch (const std::exception& e) {
    std::cerr << "ERROR: " << e.what() << "\n";
    return 1;
  }
  return 0;
}

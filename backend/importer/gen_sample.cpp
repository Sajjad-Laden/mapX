// mapx_gen_sample: writes the synthetic sample network to a .mxg file (for inspection / demos).
#include <iostream>

#include "graph/graph_io.hpp"
#include "graph/sample_graph.hpp"

int main(int argc, char** argv) {
  const std::string out = argc > 1 ? argv[1] : "data/sample/sample.mxg";
  try {
    const mapx::Graph g = mapx::build_sample_graph();
    mapx::save_graph(g, out);
    std::cout << "Wrote SYNTHETIC sample graph (" << g.num_nodes() << " nodes, " << g.num_edges() << " edges) to " << out << "\n";
  } catch (const std::exception& e) {
    std::cerr << "ERROR: " << e.what() << "\n";
    return 1;
  }
  return 0;
}

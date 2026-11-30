// Plain-text graph file (.mxg). Human-readable, diffable, platform independent.
#pragma once
#include <string>

#include "graph/graph.hpp"

namespace mapx {

void save_graph(const Graph& g, const std::string& path);   // throws std::runtime_error
Graph load_graph(const std::string& path);                  // throws std::runtime_error

}  // namespace mapx

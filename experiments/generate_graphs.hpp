// Deterministic synthetic graph families for tests and benchmarks.
// All families have geometric coordinates and edge lengths >= the straight-line distance of their
// endpoints, so the haversine heuristic is admissible and consistent for A*.
#pragma once
#include <cstdint>
#include <string>

#include "graph/graph.hpp"

namespace mapx {

enum class GraphFamily { Random, Grid, RoadLike };
const char* to_string(GraphFamily f);

// Returns the largest strongly connected component of the generated graph, so every query is
// answerable. The number of vertices is close to (but not exactly) n_vertices.
Graph generate_graph(GraphFamily family, int n_vertices, std::uint64_t seed);

// Small deterministic RNG (identical on all platforms).
class Rng {
 public:
  explicit Rng(std::uint64_t seed) : s_(seed * 0x9E3779B97F4A7C15ULL + 0x1234567ULL) {}
  std::uint64_t next() {
    s_ += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = s_;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
  }
  double uniform() { return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0); }
  double uniform(double a, double b) { return a + (b - a) * uniform(); }
  std::uint32_t below(std::uint32_t n) { return static_cast<std::uint32_t>(next() % n); }
 private:
  std::uint64_t s_;
};

}  // namespace mapx

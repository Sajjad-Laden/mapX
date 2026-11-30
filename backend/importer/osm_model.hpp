// Minimal in-memory model of OpenStreetMap data (only what routing needs).
#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace mapx {

using Tags = std::unordered_map<std::string, std::string>;

struct OsmNode {
  std::int64_t id = 0;
  double lat = 0, lon = 0;
  Tags tags;
};
struct OsmWay {
  std::int64_t id = 0;
  std::vector<std::int64_t> nodes;
  Tags tags;
};
struct OsmData {
  std::unordered_map<std::int64_t, OsmNode> nodes;
  std::vector<OsmWay> ways;
  std::string timestamp;  // OSM data timestamp when the source provides one
};

}  // namespace mapx

#pragma once
#include <string>

#include "importer/osm_model.hpp"

namespace mapx {
// Parses the JSON produced by the Overpass API (out:json). Throws std::runtime_error on failure.
OsmData parse_overpass_json(const std::string& path);
}  // namespace mapx

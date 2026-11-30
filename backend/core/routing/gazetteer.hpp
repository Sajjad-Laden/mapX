// Local place search (prefix matching on name tokens). Works offline and does not call
// Nominatim, so it respects the public geocoder's "no autocomplete" policy.
#pragma once
#include <string>
#include <vector>

#include "graph/graph.hpp"
#include "routing/route_models.hpp"

namespace mapx {

class Gazetteer {
 public:
  Gazetteer() = default;
  explicit Gazetteer(const Graph& g);  // places + distinct road names
  std::vector<PlaceHit> search(const std::string& query, std::size_t limit) const;
  std::size_t size() const { return entries_.size(); }

 private:
  struct Entry {
    PlaceHit hit;
    std::string norm;
    std::vector<std::string> tokens;
  };
  std::vector<Entry> entries_;
};

std::string normalize_text(const std::string& s);               // lower-case ASCII
std::vector<std::string> tokenize_text(const std::string& s);   // alnum / UTF-8 tokens

}  // namespace mapx

#include "importer/overpass_json.hpp"

#include <fstream>
#include <stdexcept>

#if __has_include(<nlohmann/json.hpp>)
#include <nlohmann/json.hpp>
#else
#include "json.hpp"
#endif

namespace mapx {

namespace {
Tags read_tags(const nlohmann::json& el) {
  Tags tags;
  auto it = el.find("tags");
  if (it == el.end() || !it->is_object()) return tags;
  for (auto t = it->begin(); t != it->end(); ++t)
    if (t.value().is_string()) tags[t.key()] = t.value().get<std::string>();
  return tags;
}
}  // namespace

OsmData parse_overpass_json(const std::string& path) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot open " + path);
  nlohmann::json doc;
  try {
    doc = nlohmann::json::parse(in);
  } catch (const std::exception& e) {
    throw std::runtime_error(std::string("invalid JSON in ") + path + ": " + e.what());
  }
  OsmData data;
  auto osm3s = doc.find("osm3s");
  if (osm3s != doc.end() && osm3s->is_object()) {
    auto ts = osm3s->find("timestamp_osm_base");
    if (ts != osm3s->end() && ts->is_string()) data.timestamp = ts->get<std::string>();
  }
  auto elements = doc.find("elements");
  if (elements == doc.end() || !elements->is_array())
    throw std::runtime_error("no 'elements' array: is this an Overpass JSON file?");
  for (const auto& el : *elements) {
    const auto type_it = el.find("type");
    const auto id_it = el.find("id");
    if (type_it == el.end() || id_it == el.end() || !type_it->is_string() || !id_it->is_number_integer()) continue;
    const std::string type = type_it->get<std::string>();
    const long long id = id_it->get<long long>();
    if (type == "node") {
      const auto lat = el.find("lat"), lon = el.find("lon");
      if (lat == el.end() || lon == el.end() || !lat->is_number() || !lon->is_number()) continue;
      OsmNode n;
      n.id = id;
      n.lat = lat->get<double>();
      n.lon = lon->get<double>();
      n.tags = read_tags(el);
      auto existing = data.nodes.find(id);
      // The same node can appear twice (selected and recursed): keep the copy that has tags.
      if (existing == data.nodes.end() || (existing->second.tags.empty() && !n.tags.empty()))
        data.nodes[id] = std::move(n);
    } else if (type == "way") {
      const auto nodes = el.find("nodes");
      if (nodes == el.end() || !nodes->is_array()) continue;
      OsmWay w;
      w.id = id;
      for (const auto& nid : *nodes)
        if (nid.is_number_integer()) w.nodes.push_back(nid.get<long long>());
      w.tags = read_tags(el);
      data.ways.push_back(std::move(w));
    }
  }
  return data;
}

}  // namespace mapx

#include "routing/gazetteer.hpp"

#include <algorithm>
#include <unordered_set>

namespace mapx {

std::string normalize_text(const std::string& s) {
  std::string out = s;
  for (char& c : out)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return out;
}

std::vector<std::string> tokenize_text(const std::string& s) {
  std::vector<std::string> toks;
  std::string cur;
  for (unsigned char ch : normalize_text(s)) {
    const bool word = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch >= 0x80;
    if (word) cur.push_back(static_cast<char>(ch));
    else if (!cur.empty()) { toks.push_back(cur); cur.clear(); }
  }
  if (!cur.empty()) toks.push_back(cur);
  return toks;
}

Gazetteer::Gazetteer(const Graph& g) {
  auto add = [&](PlaceHit hit) {
    Entry e;
    e.norm = normalize_text(hit.name);
    e.tokens = tokenize_text(hit.name);
    e.hit = std::move(hit);
    if (!e.tokens.empty()) entries_.push_back(std::move(e));
  };
  for (const auto& p : g.places) add({p.name, p.kind, p.pos});
  std::unordered_set<std::uint32_t> seen;
  for (EdgeId id = 0; id < g.num_edges(); ++id) {
    const Edge& e = g.edge(id);
    if (e.name == 0 || !seen.insert(e.name).second) continue;
    add({g.name(e.name), "road", g.pos(g.edge_from(id))});
  }
}

std::vector<PlaceHit> Gazetteer::search(const std::string& query, std::size_t limit) const {
  const auto qt = tokenize_text(query);
  const std::string qn = normalize_text(query);
  if (qt.empty() || limit == 0) return {};
  struct Scored { double score; const Entry* e; };
  std::vector<Scored> scored;
  for (const auto& e : entries_) {
    bool ok = true;
    for (const auto& q : qt) {
      bool hit = false;
      for (const auto& t : e.tokens)
        if (t.compare(0, q.size(), q) == 0) { hit = true; break; }
      if (!hit) { ok = false; break; }
    }
    if (!ok) continue;
    double score = 0;
    if (e.norm.compare(0, qn.size(), qn) == 0) score += 100;
    if (e.tokens.front().compare(0, qt.front().size(), qt.front()) == 0) score += 30;
    if (e.hit.kind != "road") score += 5;  // prefer named places over roads on ties
    score -= static_cast<double>(e.norm.size()) / 10.0;
    scored.push_back({score, &e});
  }
  std::sort(scored.begin(), scored.end(), [](const Scored& a, const Scored& b) {
    if (a.score != b.score) return a.score > b.score;
    return a.e->hit.name < b.e->hit.name;
  });
  std::vector<PlaceHit> out;
  for (std::size_t i = 0; i < scored.size() && i < limit; ++i) out.push_back(scored[i].e->hit);
  return out;
}

}  // namespace mapx

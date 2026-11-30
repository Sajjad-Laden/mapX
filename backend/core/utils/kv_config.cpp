#include "utils/kv_config.hpp"

#include <cstdlib>
#include <fstream>
#include <sstream>

namespace mapx {

namespace {
std::string trim(const std::string& s) {
  const auto a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  const auto b = s.find_last_not_of(" \t\r\n");
  return s.substr(a, b - a + 1);
}
}  // namespace

KvConfig KvConfig::parse(const std::string& text) {
  KvConfig c;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    const auto hash = line.find('#');
    if (hash != std::string::npos) line.resize(hash);
    const auto eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = trim(line.substr(0, eq));
    if (!k.empty()) c.values_[k] = trim(line.substr(eq + 1));
  }
  return c;
}

KvConfig KvConfig::load(const std::string& path) {
  std::ifstream f(path);
  if (!f) return KvConfig();
  std::stringstream ss;
  ss << f.rdbuf();
  return parse(ss.str());
}

double KvConfig::get_double(const std::string& key, double def) const {
  auto it = values_.find(key);
  if (it == values_.end()) return def;
  char* end = nullptr;
  const double v = std::strtod(it->second.c_str(), &end);
  return end == it->second.c_str() ? def : v;
}
int KvConfig::get_int(const std::string& key, int def) const {
  return static_cast<int>(get_double(key, def));
}
std::string KvConfig::get_string(const std::string& key, const std::string& def) const {
  auto it = values_.find(key);
  return it == values_.end() ? def : it->second;
}

std::string env_or(const char* name, const std::string& def) {
  const char* v = std::getenv(name);
  return (v && *v) ? std::string(v) : def;
}

void load_dotenv(const std::string& path) {
  std::ifstream f(path);
  if (!f) return;
  std::string line;
  while (std::getline(f, line)) {
    line = trim(line);
    if (line.empty() || line[0] == '#') continue;
    const auto eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = trim(line.substr(0, eq));
    std::string v = trim(line.substr(eq + 1));
    // strip a trailing "# comment" for unquoted values
    if (!v.empty() && v.front() != '"' && v.front() != '\'') {
      const auto h = v.find(" #");
      if (h != std::string::npos) v = trim(v.substr(0, h));
    }
    if (v.size() >= 2 && ((v.front() == '"' && v.back() == '"') || (v.front() == '\'' && v.back() == '\'')))
      v = v.substr(1, v.size() - 2);
    if (k.empty() || std::getenv(k.c_str())) continue;
#ifdef _WIN32
    _putenv_s(k.c_str(), v.c_str());
#else
    setenv(k.c_str(), v.c_str(), 0);
#endif
  }
}

}  // namespace mapx

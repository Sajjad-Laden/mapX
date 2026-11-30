// Tiny "key=value" config reader (comments start with #). No external dependencies.
#pragma once
#include <map>
#include <string>

namespace mapx {

class KvConfig {
 public:
  static KvConfig load(const std::string& path);  // missing file => empty config
  static KvConfig parse(const std::string& text);
  bool has(const std::string& key) const { return values_.count(key) != 0; }
  double get_double(const std::string& key, double def) const;
  int get_int(const std::string& key, int def) const;
  std::string get_string(const std::string& key, const std::string& def) const;

 private:
  std::map<std::string, std::string> values_;
};

// Returns the environment variable, or `def` if it is unset/empty.
std::string env_or(const char* name, const std::string& def);
// Loads KEY=VALUE lines from a .env file without overriding variables that are already set.
void load_dotenv(const std::string& path);

}  // namespace mapx

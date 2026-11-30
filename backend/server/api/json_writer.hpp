// Minimal streaming JSON writer (no dependencies). Handles commas, escaping and NaN/Inf.
#pragma once
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace mapx {

class JsonWriter {
 public:
  JsonWriter& begin_object() { comma(); out_ += '{'; first_.push_back(1); return *this; }
  JsonWriter& end_object() { out_ += '}'; first_.pop_back(); return *this; }
  JsonWriter& begin_array() { comma(); out_ += '['; first_.push_back(1); return *this; }
  JsonWriter& end_array() { out_ += ']'; first_.pop_back(); return *this; }

  JsonWriter& key(std::string_view k) {
    comma();
    write_string(k);
    out_ += ':';
    after_key_ = true;
    return *this;
  }
  JsonWriter& value(std::string_view s) { comma(); write_string(s); return *this; }
  JsonWriter& value(const std::string& s) { return value(std::string_view(s)); }
  JsonWriter& value(const char* s) { return value(std::string_view(s)); }
  JsonWriter& value(bool b) { comma(); out_ += b ? "true" : "false"; return *this; }
  JsonWriter& value(double d, int precision = 6) {
    comma();
    if (!std::isfinite(d)) { out_ += "null"; return *this; }
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.*f", precision, d);
    out_ += buf;
    return *this;
  }
  template <class T, std::enable_if_t<std::is_integral_v<T> && !std::is_same_v<T, bool>, int> = 0>
  JsonWriter& value(T v) { comma(); out_ += std::to_string(v); return *this; }
  JsonWriter& null() { comma(); out_ += "null"; return *this; }

  // Convenience: "key": value
  template <class T> JsonWriter& field(std::string_view k, const T& v) { key(k); return value(v); }
  JsonWriter& field(std::string_view k, double v, int precision) { key(k); return value(v, precision); }
  JsonWriter& coordinate(double lon, double lat) {  // GeoJSON order: [lon, lat]
    begin_array(); value(lon, 6); value(lat, 6); return end_array();
  }

  const std::string& str() const { return out_; }

 private:
  void comma() {
    if (after_key_) { after_key_ = false; return; }
    if (first_.empty()) return;
    if (first_.back()) first_.back() = 0;
    else out_ += ',';
  }
  void write_string(std::string_view s) {
    out_ += '"';
    for (unsigned char c : s) {
      switch (c) {
        case '"': out_ += "\\\""; break;
        case '\\': out_ += "\\\\"; break;
        case '\n': out_ += "\\n"; break;
        case '\r': out_ += "\\r"; break;
        case '\t': out_ += "\\t"; break;
        default:
          if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); out_ += b; }
          else out_ += static_cast<char>(c);
      }
    }
    out_ += '"';
  }
  std::string out_;
  std::vector<char> first_;
  bool after_key_ = false;
};

}  // namespace mapx

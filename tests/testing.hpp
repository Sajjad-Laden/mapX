// Minimal dependency-free test framework (so `ctest` works without downloading anything).
#pragma once
#include <cmath>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace mapx_test {

struct Failure {
  std::string msg;
};
struct Case {
  std::string name;
  std::function<void()> fn;
};
inline std::vector<Case>& registry() {
  static std::vector<Case> r;
  return r;
}
struct Registrar {
  Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

}  // namespace mapx_test

#define TEST(name)                                           \
  static void name();                                        \
  static mapx_test::Registrar registrar_##name(#name, name); \
  static void name()

#define CHECK(cond)                                                                       \
  do {                                                                                    \
    if (!(cond)) {                                                                        \
      std::ostringstream os_;                                                             \
      os_ << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #cond;                     \
      throw mapx_test::Failure{os_.str()};                                                \
    }                                                                                     \
  } while (0)

#define CHECK_EQ(a, b)                                                                    \
  do {                                                                                    \
    auto va_ = (a);                                                                       \
    auto vb_ = (b);                                                                       \
    if (!(va_ == vb_)) {                                                                  \
      std::ostringstream os_;                                                             \
      os_ << __FILE__ << ":" << __LINE__ << ": CHECK_EQ failed: " #a " == " #b " (" << va_ \
          << " vs " << vb_ << ")";                                                        \
      throw mapx_test::Failure{os_.str()};                                                \
    }                                                                                     \
  } while (0)

#define CHECK_NEAR(a, b, eps)                                                             \
  do {                                                                                    \
    double va_ = (a), vb_ = (b);                                                          \
    if (!(std::fabs(va_ - vb_) <= (eps))) {                                               \
      std::ostringstream os_;                                                             \
      os_ << __FILE__ << ":" << __LINE__ << ": CHECK_NEAR failed: " #a " ~ " #b " (" << va_ \
          << " vs " << vb_ << ")";                                                        \
      throw mapx_test::Failure{os_.str()};                                                \
    }                                                                                     \
  } while (0)

// Expects `expr` to throw mapx::ApiError with the given status.
#define CHECK_API_ERROR(expr, expected_status)                                            \
  do {                                                                                    \
    bool thrown_ = false;                                                                 \
    try {                                                                                 \
      (void)(expr);                                                                       \
    } catch (const mapx::ApiError& e_) {                                                  \
      thrown_ = true;                                                                     \
      if (e_.status() != (expected_status)) {                                             \
        std::ostringstream os_;                                                           \
        os_ << __FILE__ << ":" << __LINE__ << ": wrong status " << e_.status() << " ("    \
            << e_.code() << ")";                                                          \
        throw mapx_test::Failure{os_.str()};                                              \
      }                                                                                   \
    }                                                                                     \
    if (!thrown_) {                                                                       \
      std::ostringstream os_;                                                             \
      os_ << __FILE__ << ":" << __LINE__ << ": expected ApiError from " #expr;            \
      throw mapx_test::Failure{os_.str()};                                                \
    }                                                                                     \
  } while (0)

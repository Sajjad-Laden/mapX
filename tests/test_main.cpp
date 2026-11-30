#include "testing.hpp"

int main(int argc, char** argv) {
  const std::string filter = argc > 1 ? argv[1] : "";
  int failed = 0, run = 0;
  for (const auto& c : mapx_test::registry()) {
    if (!filter.empty() && c.name.find(filter) == std::string::npos) continue;
    ++run;
    try {
      c.fn();
      std::cout << "[ PASS ] " << c.name << "\n";
    } catch (const mapx_test::Failure& f) {
      ++failed;
      std::cout << "[ FAIL ] " << c.name << "\n         " << f.msg << "\n";
    } catch (const std::exception& e) {
      ++failed;
      std::cout << "[ FAIL ] " << c.name << "\n         unexpected exception: " << e.what() << "\n";
    }
  }
  std::cout << "\n" << (run - failed) << "/" << run << " tests passed\n";
  return failed == 0 ? 0 : 1;
}

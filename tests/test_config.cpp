#include <cstdio>
#include <fstream>

#include "testing.hpp"
#include "utils/kv_config.hpp"

using namespace mapx;

TEST(kv_config_parses_comments_whitespace_and_defaults) {
  const auto c = KvConfig::parse("# header\n a = 1.5  # trailing\nname=hello world\n\nbroken line\nint=7\n");
  CHECK_NEAR(c.get_double("a", 0), 1.5, 1e-12);
  CHECK_EQ(c.get_int("int", 0), 7);
  CHECK(c.get_string("name", "") == "hello world");
  CHECK_NEAR(c.get_double("missing", 3.25), 3.25, 1e-12);
  CHECK(!c.has("broken line"));
  CHECK(KvConfig::load("this/file/does/not/exist.conf").get_int("x", 5) == 5);
}

TEST(dotenv_strips_inline_comments_and_never_overrides_existing_variables) {
  const std::string path = "mapx_dotenv_test.env";
  {
    std::ofstream f(path);
    f << "# comment\nMAPX_TEST_A=127.0.0.1   # inline comment\nMAPX_TEST_B=\"quoted value\"\nMAPX_TEST_C=from_file\n";
  }
#ifdef _WIN32
  _putenv_s("MAPX_TEST_C", "from_env");
#else
  setenv("MAPX_TEST_C", "from_env", 1);
#endif
  load_dotenv(path);
  std::remove(path.c_str());
  CHECK(env_or("MAPX_TEST_A", "") == "127.0.0.1");
  CHECK(env_or("MAPX_TEST_B", "") == "quoted value");
  CHECK(env_or("MAPX_TEST_C", "") == "from_env");
  CHECK(env_or("MAPX_TEST_UNSET_VARIABLE", "default") == "default");
}

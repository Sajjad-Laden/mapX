// mapx_bench: measures Dijkstra, A* and Bellman-Ford on three synthetic graph families.
// Every number in results/ comes from running this program; nothing is typed in by hand.
// Each query is also cross-checked: all three algorithms must return the same optimal cost.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>

#include "algorithms/shortest_path.hpp"
#include "generate_graphs.hpp"
#include "traffic/traffic.hpp"

#if defined(__linux__) || defined(__APPLE__)
#include <sys/resource.h>
#endif

using namespace mapx;
using Clock = std::chrono::steady_clock;

namespace {

long peak_rss_kb() {
#if defined(__linux__)
  rusage u{};
  getrusage(RUSAGE_SELF, &u);
  return u.ru_maxrss;            // kilobytes on Linux
#elif defined(__APPLE__)
  rusage u{};
  getrusage(RUSAGE_SELF, &u);
  return u.ru_maxrss / 1024;     // bytes on macOS
#else
  return -1;                     // not measured on this platform
#endif
}

struct Summary { double mean = 0, stddev = 0, min = 0, median = 0; };
Summary summarize(std::vector<double> v) {
  Summary s;
  if (v.empty()) return s;
  std::sort(v.begin(), v.end());
  s.min = v.front();
  s.median = v[v.size() / 2];
  for (double x : v) s.mean += x;
  s.mean /= static_cast<double>(v.size());
  if (v.size() > 1) {
    double ss = 0;
    for (double x : v) ss += (x - s.mean) * (x - s.mean);
    s.stddev = std::sqrt(ss / static_cast<double>(v.size() - 1));  // sample standard deviation
  }
  return s;
}

std::vector<int> parse_ints(const std::string& s) {
  std::vector<int> out;
  std::stringstream ss(s);
  std::string tok;
  while (std::getline(ss, tok, ',')) out.push_back(std::stoi(tok));
  return out;
}

std::string cpu_model() {
  std::ifstream f("/proc/cpuinfo");
  std::string line;
  while (std::getline(f, line))
    if (line.rfind("model name", 0) == 0) return line.substr(line.find(':') + 2);
  return "unknown";
}

}  // namespace

int main(int argc, char** argv) {
  std::string out_csv = "results/performance.csv", raw_csv = "results/raw_queries.csv", machine = "results/machine.txt";
  std::vector<int> sizes{100, 200, 400, 800, 1600, 3200};
  std::vector<GraphFamily> families{GraphFamily::Random, GraphFamily::Grid, GraphFamily::RoadLike};
  int queries = 30;
  std::uint64_t seed = 1;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--out") out_csv = next();
    else if (a == "--raw") raw_csv = next();
    else if (a == "--machine") machine = next();
    else if (a == "--sizes") sizes = parse_ints(next());
    else if (a == "--queries") queries = std::stoi(next());
    else if (a == "--seed") seed = std::stoull(next());
    else { std::cerr << "unknown argument " << a << "\n"; return 2; }
  }

  std::ofstream summary(out_csv), raw(raw_csv);
  if (!summary || !raw) { std::cerr << "cannot write output files (does the results/ directory exist?)\n"; return 1; }
  summary << "family,n_requested,vertices,edges,algorithm,queries,mean_ms,std_ms,min_ms,median_ms,"
             "mean_nodes_expanded,mean_relaxations,mean_passes,mean_algo_bytes,graph_bytes,peak_rss_kb\n";
  raw << "family,n_requested,vertices,edges,algorithm,query_index,source,target,time_ms,nodes_expanded,relaxations,cost\n";

  const char* algo_names[3] = {"dijkstra", "astar", "bellman_ford"};
  for (GraphFamily fam : families) {
    for (int n : sizes) {
      const Graph g = generate_graph(fam, n, seed * 1000003ULL + static_cast<std::uint64_t>(n));
      const Weights w = distance_weights(g);
      const double scale = min_cost_per_meter(g, w);
      Rng rng(seed * 7919ULL + static_cast<std::uint64_t>(n));
      std::vector<std::pair<NodeId, NodeId>> qs;
      while (static_cast<int>(qs.size()) < queries) {
        const NodeId s = rng.below(static_cast<std::uint32_t>(g.num_nodes()));
        const NodeId t = rng.below(static_cast<std::uint32_t>(g.num_nodes()));
        if (s != t) qs.emplace_back(s, t);
      }
      // warm-up (not recorded)
      dijkstra(g, w, qs[0].first, qs[0].second);
      astar(g, w, qs[0].first, qs[0].second, scale);
      bellman_ford(g, w, qs[0].first, qs[0].second);

      std::vector<double> times[3], expanded[3], relax[3], passes[3], bytes[3];
      for (int qi = 0; qi < queries; ++qi) {
        const NodeId s = qs[qi].first, t = qs[qi].second;
        PathResult res[3];
        double ms[3];
        for (int a = 0; a < 3; ++a) {
          const auto t0 = Clock::now();
          if (a == 0) res[a] = dijkstra(g, w, s, t);
          else if (a == 1) res[a] = astar(g, w, s, t, scale);
          else res[a] = bellman_ford(g, w, s, t);
          ms[a] = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
        }
        for (int a = 1; a < 3; ++a) {
          if (!res[a].found || !res[0].found || std::fabs(res[a].cost - res[0].cost) > 1e-6 * std::max(1.0, res[0].cost)) {
            std::cerr << "ERROR: algorithms disagree (family " << to_string(fam) << ", n " << n << ", query " << qi << ")\n";
            return 3;
          }
        }
        for (int a = 0; a < 3; ++a) {
          times[a].push_back(ms[a]);
          expanded[a].push_back(static_cast<double>(res[a].stats.nodes_expanded));
          relax[a].push_back(static_cast<double>(res[a].stats.relaxations));
          passes[a].push_back(static_cast<double>(res[a].stats.passes));
          bytes[a].push_back(static_cast<double>(res[a].stats.working_bytes));
          raw << to_string(fam) << ',' << n << ',' << g.num_nodes() << ',' << g.num_edges() << ',' << algo_names[a] << ','
              << qi << ',' << s << ',' << t << ',' << ms[a] << ',' << res[a].stats.nodes_expanded << ','
              << res[a].stats.relaxations << ',' << res[a].cost << '\n';
        }
      }
      for (int a = 0; a < 3; ++a) {
        const Summary st = summarize(times[a]);
        summary << to_string(fam) << ',' << n << ',' << g.num_nodes() << ',' << g.num_edges() << ',' << algo_names[a] << ','
                << queries << ',' << st.mean << ',' << st.stddev << ',' << st.min << ',' << st.median << ','
                << summarize(expanded[a]).mean << ',' << summarize(relax[a]).mean << ',' << summarize(passes[a]).mean << ','
                << summarize(bytes[a]).mean << ',' << g.approx_bytes() << ',' << peak_rss_kb() << '\n';
      }
      std::printf("%-9s n=%-5d V=%-5zu E=%-6zu  dijkstra %.4f ms | astar %.4f ms | bellman-ford %.4f ms\n", to_string(fam), n,
                  g.num_nodes(), g.num_edges(), summarize(times[0]).mean, summarize(times[1]).mean, summarize(times[2]).mean);
      std::fflush(stdout);
    }
  }

  std::ofstream m(machine);
  const std::time_t now = std::time(nullptr);
  char date[64];
  std::strftime(date, sizeof date, "%Y-%m-%d %H:%M:%S UTC", std::gmtime(&now));
#if defined(__VERSION__)
  const std::string compiler = __VERSION__;
#elif defined(_MSC_VER)
  const std::string compiler = "MSVC " + std::to_string(_MSC_VER);
#else
  const std::string compiler = "unknown";
#endif
  m << "date: " << date << "\ncompiler: " << compiler << "\ncpu: " << cpu_model()
    << "\nhardware_threads: " << std::thread::hardware_concurrency()
#ifdef NDEBUG
    << "\nbuild: Release (NDEBUG defined)"
#else
    << "\nbuild: NOT a release build (NDEBUG not defined) - timings are not representative"
#endif
    << "\nseed: " << seed << "\nqueries_per_configuration: " << queries
    << "\nnote: peak_rss_kb is the process-wide peak so far (-1 = not measured on this platform)\n";
  std::cout << "Wrote " << out_csv << ", " << raw_csv << ", " << machine << "\n";
  return 0;
}

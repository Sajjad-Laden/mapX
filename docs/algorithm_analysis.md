# Algorithm analysis

## 1. Formulation

The road network is a directed graph G = (V, E). Vertices are intersections and dead ends; a directed edge is a road segment between two vertices (one-way roads have a single direction). Each edge e has a length `len(e)` (metres, measured along the real road geometry), a base speed `v(e)` and, under traffic, a speed factor `f(e)` in (0, 1].

* distance weight: `w_d(e) = len(e)`
* time weight: `w_t(e) = len(e) / (v(e) * f(e))` (seconds). In minutes: `(km / km/h) * 60`.

Every query asks for a minimum-cost path under one of these non-negative weight functions.

## 2. Dijkstra (binary heap, lazy deletion)

```
dijkstra(G, w, s, t):
  dist[*] = inf; dist[s] = 0; PQ = {(0, s)}
  while PQ not empty:
    (d, u) = PQ.pop_min()
    if done[u]: continue            # stale entry
    done[u] = true
    if u == t: break
    for each edge e = (u, v):
      if dist[u] + w(e) < dist[v]:
        dist[v] = dist[u] + w(e); parent[v] = e; PQ.push((dist[v], v))
  rebuild the path from parent[] starting at t
```

*Correctness.* Invariant: when `u` is popped for the first time, `dist[u]` is the true shortest distance. Suppose a cheaper path to `u` existed; it leaves the set of finished vertices through some edge (x, y) with `y` unfinished and `dist[y] <= dist[x] + w(x,y) <= cost(path prefix) <= cost(path) < dist[u]`. Then `y` would have been popped before `u` (smaller key), a contradiction. The argument needs `w >= 0`.

*Complexity.* Each edge causes at most one push, so the heap holds O(E) entries and every operation costs O(log E) = O(log V): **O((V + E) log V)** time, O(V + E) space.

## 3. A*

`f(n) = g(n) + h(n)` with `h(n) = haversine(n, goal) * c`, where `c = min over edges of w(e)/len(e)` (computed from the weight vector in use). So `c = 1` for distance and `c = 1 / v_max` (in s/m, including traffic) for time.

*Admissible.* Every edge length is the sum of haversine distances along its geometry, hence `len(e) >= haversine(from, to)`. By the triangle inequality any path from `n` to the goal has total length at least `haversine(n, goal)`, and each edge costs at least `c * len(e)`, so `cost(path) >= c * haversine(n, goal) = h(n)`.

*Consistent.* For an edge (u, v): `h(u) = c*d(u, goal) <= c*(d(u, v) + d(v, goal)) <= c*len(e) + h(v) <= w(e) + h(v)`. With a consistent heuristic `g(u)` is final when `u` is popped, so a closed set suffices (no re-opening) and A* never expands more vertices than Dijkstra (up to ties). The implementation relies on this.

*Traffic.* `c` is recomputed from the traffic-adjusted weights, so the heuristic stays valid for every snapshot. Alternative-route search only multiplies weights by factors >= 1, so the original `c` remains a valid lower bound.

*Complexity.* Worst case equal to Dijkstra, O((V + E) log V); in practice far fewer vertices are expanded when the heuristic is informative (see section 7).

## 4. Bellman-Ford

```
bellman_ford(G, w, s):
  dist[*] = inf; dist[s] = 0
  for pass = 1 .. V:
    changed = false
    for each edge (u, v): if dist[u] + w < dist[v]: dist[v] = dist[u] + w; changed = true
    if not changed: break                 # early termination
    if pass == V: negative cycle reachable from s
```

*Correctness.* After `k` passes every vertex whose shortest path has at most `k` edges has the right distance. A shortest path has at most V-1 edges, so V-1 passes suffice; an improvement in pass V proves a reachable negative cycle.

*Complexity.* **O(V E)** worst case. With early termination the number of passes is bounded by the largest hop count of a shortest path (+1), so on road-like graphs the cost is roughly `passes * E`. It supports negative weights, which Dijkstra does not, but real travel times are never negative, so it is included for comparison, not for production routing. The server gives it a time budget (`bellman_ford_budget_ms`).

## 5. Supporting algorithms

* **Tarjan SCC** (iterative, O(V + E)) keeps the largest strongly connected component of the imported graph.
* **Nearest-node snapping**: uniform grid over metres-projected coordinates; the ring search stops as soon as the best candidate is closer than the inner radius of the next ring, so the result is the exact nearest vertex (tested against brute force). Expected O(1) per query for uniformly spread vertices.
* **Alternative routes (penalty method)**: repeatedly multiply the weights of already-found routes by `alt_penalty`, re-run the search, and accept a candidate only if its cost under the original weights is at most `alt_max_stretch` times the best route and it shares less than `alt_max_overlap` of its length with every accepted route. This produces plausible alternatives cheaply; it gives no optimality guarantee (unlike Yen's k-shortest paths, which tends to return near-duplicates on road networks).
* **Steps**: consecutive edges with the same road name are merged; the manoeuvre comes from the bearing change between the last segment of one step and the first segment of the next.

## 6. Experimental methodology

`experiments/benchmark.cpp` (target `mapx_bench`) generates three graph families with a fixed seed:

| family | construction |
|---|---|
| random | uniformly placed vertices, a directed Hamiltonian cycle plus 3 random out-edges per vertex |
| grid | square grid, 100 m spacing, two-way streets |
| road-like | jittered grid, 20% of local streets removed, 15% one-way, faster arterials every 8th line, rare diagonals; largest SCC kept |

Sizes are 100, 200, 400, 800, 1600, 3200 vertices. For each size, 30 random source-target pairs are timed once per algorithm after a warm-up run (`steady_clock`, Release build). Reported: mean, sample standard deviation, minimum and median time, vertices expanded, relaxations, Bellman-Ford passes, the algorithm's working-set bytes (size of its own arrays and peak heap, counted by the code, not an OS measurement) and the graph's size. **Every query is cross-checked: the three algorithms must return the same optimal cost, otherwise the benchmark aborts.** Raw per-query data: `results/raw_queries.csv`; summary: `results/performance.csv`; machine description: `results/machine.txt`; fitted exponents: `results/scaling_exponents.csv`; plots: `results/plots/`.

## 7. Results from the committed run

Run on the machine in `results/machine.txt` (single shared vCPU, so timings are noisy). **Re-run `mapx_bench` on your own machine before quoting numbers.** The empirical scaling exponent is the slope of log(time) against log(V).

| family | Dijkstra | A* | Bellman-Ford |
|---|---|---|---|
| random | 1.02 | 0.97 | 1.14 |
| grid | 1.05 | 0.92 | 1.37 |
| road-like | 1.06 | 0.92 | 1.41 |

Mean query time at about 3200 vertices (ms, from `results/performance.csv`):

| family | Dijkstra | A* | Bellman-Ford |
|---|---|---|---|
| random | 0.245 | 0.222 | 0.254 |
| grid | 0.172 | 0.116 | 0.715 |
| road-like | 0.144 | 0.082 | 0.931 |

Observations (what the data supports):

* Dijkstra and A* scale close to linearly in this range, consistent with O((V + E) log V) on sparse graphs where E is proportional to V (the log factor is hard to separate from noise over one decade of sizes).
* On grid and road-like graphs A* expands about 3x fewer vertices than Dijkstra and is faster (about 1.5x on grid and 1.8x on road-like at 3200 vertices). On random graphs the haversine heuristic is uninformative (edges join far-apart vertices), A* expands fewer vertices than Dijkstra (about 840 vs 1560) but the time difference is within one standard deviation.
* Bellman-Ford's exponent is about 1.4 on grid and road-like graphs: with early termination the cost is `passes * E`, and the number of passes grows with the hop-diameter of the graph (about sqrt(V) for planar-like graphs), giving roughly V^1.5. On random graphs the diameter is small (about 9 passes at 3200 vertices), so it behaves almost like a linear algorithm there. The worst-case O(V E) is therefore not reached on these inputs; it would be on long path-like graphs.
* Working memory grows linearly in V for all three algorithms (fitted exponent 0.96 to 1.0).

## 8. Limitations

* Benchmarks use synthetic graphs and one machine; they say nothing about the speed of the algorithms on real Dhaka data until the benchmark is also run on the imported graph.
* Travel times are estimates from per-class speed assumptions and simulated traffic, not measurements.
* No turn restrictions or turn costs, no public transport, no live traffic.
* Alternatives come from a heuristic (penalty method).
* Nearest-node snapping can pick a node some distance along the road; edge snapping is a planned improvement.

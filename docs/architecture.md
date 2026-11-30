# MapX architecture

```mermaid
flowchart LR
  subgraph Offline["Offline pipeline (run once)"]
    A["OSM extract<br/>(Overpass JSON, cached)"] --> B["mapx_import<br/>filter, split ways, SCC"] --> C[("Graph file<br/>data/processed/*.mxg")]
  end
  C -->|loaded at startup| S
  subgraph Server["mapx_server (C++17)"]
    S["Graph + spatial index"] --- AL["Algorithms<br/>Dijkstra / A* / Bellman-Ford"]
    S --- T["Traffic provider<br/>(simulated)"]
    AL --- API["REST API /api/v1"]
    T --- API
  end
  API <-->|JSON / GeoJSON| UI["Browser: Leaflet + OSM tiles"]
```

## Modules

| Path | Responsibility |
|---|---|
| `backend/core/models` | ids, enums, `ApiError` |
| `backend/core/geographic` | haversine, bearing, bounding boxes, uniform-grid nearest-node index |
| `backend/core/graph` | adjacency-list `Graph`, Tarjan SCC, text file IO (`.mxg`), synthetic sample network |
| `backend/core/algorithms` | **Dijkstra, A*, Bellman-Ford written from scratch** |
| `backend/core/traffic` | `TrafficProvider` interface, seeded `SimulatedTrafficProvider`, `LiveTrafficProvider` (deliberately unavailable), edge-weight builders |
| `backend/core/routing` | `RouteService` (snapping, weights, alternatives, steps, comparison), local place search |
| `backend/server/api` | HTTP-independent handlers + JSON writer (unit-testable without sockets) |
| `backend/server/main.cpp` | cpp-httplib glue: routes, static files, env configuration |
| `backend/importer` | OSM -> graph builder, Overpass JSON adapter (nlohmann/json), CLI |
| `frontend/` | static Leaflet app (no build step) |
| `experiments/` | graph generators, benchmark, plotting |
| `tests/` | dependency-free test runner (`ctest`) |

## Decisions worth defending

1. **Topology is immutable; weights are data.** An edge stores length and base speed. Traffic lives in per-edge arrays indexed by `EdgeId`; the effective weight is computed from both. A traffic update never touches adjacency lists, and snapshots are immutable so concurrent requests are safe.
2. **Algorithms take a weight vector.** `dijkstra(g, w, s, t)` does not know whether `w` is distance, time or penalised time. One implementation serves every metric, traffic state and the alternative-route search.
3. **Metric and algorithm are separate request parameters.** The default mapping follows the project brief (distance -> Dijkstra, time -> A*), but any algorithm can run on any metric. The comparison endpoint runs all three on the same query.
4. **Vertices are intersections and dead ends only.** Shape points live in a shared geometry pool, so the graph stays small and routes still follow the real road geometry.
5. **Largest strongly connected component only.** Guarantees that a route exists between any two retained nodes (handles one-way traps and islands).
6. **A* scale is derived from the weights.** `h(n) = haversine(n, goal) * min_e(w(e)/length(e))`, recomputed for every weight set. It stays admissible and consistent for any traffic snapshot without extra assumptions.
7. **Local place search instead of a public geocoder.** Autocomplete against the public Nominatim service is not allowed by its usage policy; the gazetteer is built from the same OSM download and works offline.
8. **Simulated traffic is always labelled.** Every snapshot carries its `source`; the API and UI show it.
9. **Zero-dependency core.** Only the web server (cpp-httplib) and the OSM JSON adapter (nlohmann/json) use third-party code; the algorithms, graph, traffic, routing, tests and benchmark use the C++ standard library only.

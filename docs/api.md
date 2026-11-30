# REST API (v1)

Base path: `/api/v1`. All responses are JSON (`application/json`). Errors look like
`{"error": {"code": "outside_coverage", "message": "..."}}`.

| Status | code | Meaning |
|---|---|---|
| 400 | `bad_request`, `invalid_coordinates` | missing or malformed parameter |
| 404 | `no_route`, `not_found` | no path between the points / unknown endpoint |
| 422 | `outside_coverage`, `same_location` | point farther than `max_snap_m` from any road, or both points snap to one node |
| 501 | `live_traffic_unavailable` | live provider requested but not available |
| 504 | `search_timeout` | Bellman-Ford exceeded its time budget |

GeoJSON coordinates are `[longitude, latitude]` (Leaflet uses `[lat, lon]`).

## GET /health
`{"status":"ok","version":"0.1.0","nodes":N,"edges":M,"synthetic_data":false}`

## GET /graph/info
Counts, bounding box, centre, data source/date, `synthetic` flag, attribution, traffic provider availability, scenarios, algorithms and limits.

## GET /snap?lat=&lon=
Nearest road node: `{"node":12,"lat":..,"lon":..,"offset_m":3.2}`.

## GET /places?q=
Local place and road-name search (at least 2 characters, at most 8 results): `{"results":[{"name","kind","lat","lon"}]}`.

## GET /route
| parameter | values | default |
|---|---|---|
| `olat`, `olon`, `dlat`, `dlon` | decimal degrees | required |
| `mode` | `shortest`, `fastest`, `both` | `both` |
| `algorithm` | `auto`, `dijkstra`, `astar`, `bellman_ford` | `auto` (Dijkstra for distance, A* for time) |
| `alternatives` | 0 .. `max_alternatives` | 0 |
| `traffic` | `on`, `off` | `on` |
| `scenario` | `free_flow`, `normal`, `peak` | server default |
| `seed` | non-negative integer | server default |

Response: `traffic` (source, scenario, seed, label, `is_real_time`), `snapped` (origin/destination node and offset), and `routes[]`, each with `id` (`shortest`, `fastest`, `alt1`...), `kind`, `same_as`, `metric`, `algorithm`, `distance_m`, `duration_s`, `duration_free_s`, `segments`, `traffic_condition`, `geometry` (GeoJSON LineString), `steps[]` (maneuver, road, road_type, distance_m, duration_s, traffic) and `stats` (nodes_expanded, relaxations, runtime_ms, ...).

## GET /compare
Same parameters as `/route` (mode and alternatives ignored). Runs Dijkstra, A* and Bellman-Ford for both metrics on one query: `rows[]` with `found`, `cost`, `stats`, and `costs_agree`.

## GET /traffic
`minlat, minlon, maxlat, maxlon` (required), `zoom` (hides minor roads when zoomed out), `scenario`, `seed`. Returns a GeoJSON FeatureCollection (one feature per road piece, `properties.level` = low | medium | high) plus the same `traffic` info block and `truncated` when the 6000-feature cap was hit.

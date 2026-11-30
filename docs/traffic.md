# Traffic model

## What is real and what is not

MapX ships with **simulated** traffic only. Every traffic snapshot carries a `source` (`simulated`, `cached` or `live`). The API returns it in every route response (`traffic.source`, `traffic.is_real_time`) and the UI shows a badge ("Simulated traffic ... not real-time data"). Simulated data is never presented as live data.

## Edge weights

```
travel time (minutes) = distance_km / speed_kmh * 60
speed_kmh             = base_speed_kmh * speed_factor(traffic level)
```

`base_speed` is the `maxspeed` tag when present, otherwise a per-road-class default (`config/speeds.conf`). **These defaults are assumptions, not measurements of Dhaka traffic.** The default factors (low 1.0, medium 0.6, high 0.3) are also assumptions and are configurable in `config/traffic.conf`.

## Simulation model

For every directed edge the probability of being congested depends on

1. the scenario (`free_flow`: none; `normal`; `peak`),
2. the road class (larger roads congest more often; `sensitivity.*`),
3. the distance to a few random hot-spots (Gaussian boost, `hotspots`, `hotspot_radius_m`, `hotspot_boost`) so congestion forms clusters instead of salt-and-pepper noise.

The random numbers come from a hash (splitmix64) of the seed and the edge id, so the same graph, configuration and seed give an identical snapshot on every platform. Tests rely on this.

## Provider interface

```cpp
class TrafficProvider {
  virtual TrafficSource source() const = 0;
  virtual bool available() const = 0;
  virtual std::shared_ptr<const TrafficSnapshot> snapshot(const TrafficQuery&) const = 0;
};
```

* `SimulatedTrafficProvider`: implemented.
* `LiveTrafficProvider`: intentionally unavailable. `snapshot()` throws `ApiError(501)` and `/graph/info` reports `available: false`.

To add a provider: implement the interface, return a snapshot with the correct `source`, and construct it in `backend/server/main.cpp`. The routing code needs nothing else: weights are rebuilt from the snapshot and cached per (scenario, seed).

## Why there is no Google traffic in the graph

At the time of writing, Google's coverage table lists Bangladesh as supported for the traffic layer and driving directions, and the Routes API can return traffic-aware results. But Google's Routes API policies require that results shown on a map are shown on a Google Map and restrict caching of most Routes API content. MapX draws on Leaflet with OpenStreetMap tiles and would have to store traffic values in its own graph, which is not compatible with those terms as written. **Check the current terms yourself and ask your instructor before adding any third-party traffic source; this is not legal advice.**

Safer options for a real-data experiment: collect your own observations (for example travel times you measured) and load them through a `CachedTrafficProvider` you write, or use a data source whose licence explicitly allows use with any map.

## Geocoding

The search box uses a local gazetteer (named places and road names from the OSM download), so it needs no external service. The public Nominatim service has a strict usage policy (https://operations.osmfoundation.org/policies/nominatim/): at most one request per second, an identifying User-Agent, visible attribution, cached results, and no autocomplete. If you ever add Nominatim, call it from the server, only when the user presses a search button, with a rate limiter and a cache, and read the current policy first.

# Running and deploying MapX

## Why GitHub Pages is not enough

GitHub Pages serves static files only. MapX needs its C++ server (the routing algorithms run there), so the repository holds the code and CI, and the server runs on a host that can run a container or a long-lived process.

## Local

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
build/bin/mapx_server            # run from the repository root; open http://127.0.0.1:8080
```

## Docker

```bash
docker build -t mapx .
docker run --rm -p 8080:8080 mapx
```

The image contains the server, `frontend/`, `config/` and `data/`. The graph file `data/processed/dhaka.mxg` must be committed (or copied into the image); without it the server falls back to the synthetic sample network and says so in the UI.

## Any container host (Render, Railway, Fly.io, a VPS, ...)

1. Push the repository to GitHub (include `data/processed/dhaka.mxg`).
2. Create a web service from the repository using the `Dockerfile`.
3. The server listens on `$PORT` when `MAPX_PORT` is not set and binds to `0.0.0.0` in the container, which is what these platforms expect.
4. Optional environment variables: `MAPX_TRAFFIC_SCENARIO`, `MAPX_TRAFFIC_SEED`, `MAPX_MAX_SNAP_M`.

Plans, free tiers and limits change; check the provider's current terms. Free instances may sleep when idle.

## Before you make it public

* **Tiles**: the public OpenStreetMap tile server has a usage policy and is not meant for heavy traffic. Change `tileUrl` in `frontend/js/config.js` to a provider you may use at your volume.
* **Attribution** (OpenStreetMap contributors) must stay visible; it is part of the Leaflet attribution control.
* **Data licence**: the processed graph is derived from OpenStreetMap (ODbL). Keep the attribution in the README and UI.
* **Secrets**: nothing in the repository needs a secret. If you add a provider that does, keep the key in the host's environment variables, never in `frontend/` or in Git.
* **Abuse**: the routing endpoints are cheap but not free; put the service behind the host's rate limiting if it becomes popular.
* **Bellman-Ford** requests are capped by `bellman_ford_budget_ms`.

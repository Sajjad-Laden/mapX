#!/usr/bin/env bash
# Optional: download Leaflet 1.9.4 into frontend/assets/vendor/leaflet so the app works without a CDN.
set -euo pipefail
DIR="$(cd "$(dirname "$0")/.." && pwd)/frontend/assets/vendor/leaflet"
BASE="https://unpkg.com/leaflet@1.9.4/dist"
mkdir -p "$DIR/images"
for f in leaflet.css leaflet.js; do curl --fail --silent --show-error -L "$BASE/$f" -o "$DIR/$f"; done
for f in layers.png layers-2x.png marker-icon.png marker-icon-2x.png marker-shadow.png; do
  curl --fail --silent --show-error -L "$BASE/images/$f" -o "$DIR/images/$f"
done
echo "Leaflet 1.9.4 saved to $DIR (BSD-2-Clause license). Commit it if you deploy without CDN access."

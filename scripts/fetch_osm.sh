#!/usr/bin/env bash
# Downloads drivable roads + named places for a bounding box from the Overpass API.
# usage: scripts/fetch_osm.sh SOUTH WEST NORTH EAST data/raw/area.json
# Be polite to the public Overpass servers: download ONCE, reuse the file, keep areas modest.
set -euo pipefail
if [ $# -ne 5 ]; then
  echo "usage: $0 SOUTH WEST NORTH EAST output.json   (decimal degrees, e.g. from bboxfinder.com)" >&2
  exit 2
fi
S=$1; W=$2; N=$3; E=$4; OUT=$5
ENDPOINT="${OVERPASS_URL:-https://overpass-api.de/api/interpreter}"
UA="MapX-University-Project/0.1 (contact: ${MAPX_CONTACT:-set-MAPX_CONTACT-env-var})"
read -r -d '' QUERY <<Q || true
[out:json][timeout:300][bbox:$S,$W,$N,$E];
(
  way["highway"~"^(motorway|trunk|primary|secondary|tertiary|unclassified|residential|living_street|service)(_link)?\$"];
  node["place"~"^(city|town|suburb|neighbourhood|quarter|village|locality)\$"]["name"];
  node["amenity"~"^(hospital|university|college|school|bank|police|fire_station|bus_station|marketplace|place_of_worship)\$"]["name"];
  node["railway"="station"]["name"];
  node["tourism"]["name"];
);
out body;
>;
out skel qt;
Q
mkdir -p "$(dirname "$OUT")"
echo "Requesting $ENDPOINT for bbox $S,$W,$N,$E ..."
curl --fail --silent --show-error -A "$UA" --data-urlencode "data=$QUERY" "$ENDPOINT" -o "$OUT"
if [ "$(head -c 1 "$OUT")" != "{" ]; then
  echo "Overpass did not return JSON (server busy or query rejected). Response was:" >&2
  head -c 600 "$OUT" >&2; echo >&2
  exit 1
fi
echo "Saved $OUT ($(du -h "$OUT" | cut -f1)). Next: build/bin/mapx_import $OUT data/processed/dhaka.mxg"

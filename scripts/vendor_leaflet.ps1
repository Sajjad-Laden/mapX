# Optional (Windows): download Leaflet 1.9.4 into frontend\assets\vendor\leaflet so the app works without a CDN.
$ErrorActionPreference = "Stop"
$dir = Join-Path (Split-Path -Parent $PSScriptRoot) "frontend\assets\vendor\leaflet"
$base = "https://unpkg.com/leaflet@1.9.4/dist"
New-Item -ItemType Directory -Force -Path (Join-Path $dir "images") | Out-Null
foreach ($f in "leaflet.css", "leaflet.js") { Invoke-WebRequest "$base/$f" -OutFile (Join-Path $dir $f) }
foreach ($f in "layers.png", "layers-2x.png", "marker-icon.png", "marker-icon-2x.png", "marker-shadow.png") {
  Invoke-WebRequest "$base/images/$f" -OutFile (Join-Path $dir "images\$f")
}
Write-Host "Leaflet 1.9.4 saved to $dir"

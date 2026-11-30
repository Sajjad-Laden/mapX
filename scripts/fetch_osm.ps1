# Downloads drivable roads + named places for a bounding box from the Overpass API (Windows PowerShell).
# usage: .\scripts\fetch_osm.ps1 -South 23.73 -West 90.38 -North 23.79 -East 90.43 -Out data\raw\area.json
param(
  [Parameter(Mandatory=$true)][double]$South, [Parameter(Mandatory=$true)][double]$West,
  [Parameter(Mandatory=$true)][double]$North, [Parameter(Mandatory=$true)][double]$East,
  [Parameter(Mandatory=$true)][string]$Out
)
$ErrorActionPreference = "Stop"
$inv = [System.Globalization.CultureInfo]::InvariantCulture
$bbox = ($South, $West, $North, $East | ForEach-Object { $_.ToString($inv) }) -join ","
$endpoint = if ($env:OVERPASS_URL) { $env:OVERPASS_URL } else { "https://overpass-api.de/api/interpreter" }
$contact = if ($env:MAPX_CONTACT) { $env:MAPX_CONTACT } else { "set-MAPX_CONTACT-env-var" }
$ua = "MapX-University-Project/0.1 (contact: $contact)"
$query = @"
[out:json][timeout:300][bbox:$bbox];
(
  way["highway"~"^(motorway|trunk|primary|secondary|tertiary|unclassified|residential|living_street|service)(_link)?$"];
  node["place"~"^(city|town|suburb|neighbourhood|quarter|village|locality)$"]["name"];
  node["amenity"~"^(hospital|university|college|school|bank|police|fire_station|bus_station|marketplace|place_of_worship)$"]["name"];
  node["railway"="station"]["name"];
  node["tourism"]["name"];
);
out body;
>;
out skel qt;
"@
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Out) | Out-Null
Write-Host "Requesting $endpoint for bbox $bbox ..."
Invoke-WebRequest -Uri $endpoint -Method Post -Body @{ data = $query } -UserAgent $ua -OutFile $Out
$first = (Get-Content $Out -TotalCount 1 -Encoding utf8).Trim()[0]
if ($first -ne '{') { throw "Overpass did not return JSON (server busy or query rejected). Open $Out to read the message." }
Write-Host "Saved $Out. Next: build\bin\mapx_import $Out data\processed\dhaka.mxg"

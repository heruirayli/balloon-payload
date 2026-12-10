# Maps the GPS fixes in sd-readout.txt and saves gps-map.html, both in the repo folder
# Run scripts/read-sd.ps1 first to get a fresh readout
# Run from the repo folder: powershell -ExecutionPolicy Bypass -File scripts/map-gps.ps1 [-Sessions 2] [-Skip 0]

param(
  [int]$Sessions = 1, # How many of the latest bench-test runs to use
  [int]$Skip = 0 # How many of the latest runs to leave out first
)

$REPO_ROOT = Split-Path $PSScriptRoot -Parent # This script lives in scripts/
$INPUT_FILE = Join-Path $REPO_ROOT "sd-readout.txt"
$OUTPUT_FILE = Join-Path $REPO_ROOT "gps-map.html"
$BENCH_START = "--- FILE /bench.csv"
$FILE_END = "--- END FILE"
$HEADER_START = "ms,"

$M_PER_DEG_LAT = 110574.0 # Metres per degree of latitude
$M_PER_DEG_LON_EQUATOR = 111320.0 # Metres per degree of longitude at the equator
$SPREAD_PERCENTILE = 0.95 # Share of fixes inside the drawn circle
$MAP_ZOOM = 19
$COORD_DECIMALS = 6
$METRE_DECIMALS = 1

# Read the bench.csv part of the readout
if (-not (Test-Path $INPUT_FILE)) {
  Write-Error "No sd-readout.txt. Run scripts/read-sd.ps1 first"
  exit 1
}
$lines = Get-Content $INPUT_FILE
$inBench = $false
$runs = New-Object System.Collections.ArrayList
foreach ($line in $lines) {
  if ($line.StartsWith($BENCH_START)) {
    $inBench = $true
    continue
  }
  if ($inBench -and $line.StartsWith($FILE_END)) {
    break
  }
  if (-not $inBench) {
    continue
  }

  # A header row starts a new run
  if ($line.StartsWith($HEADER_START)) {
    [void]$runs.Add(@{ columns = $line.Split(","); rows = New-Object System.Collections.ArrayList })
  } elseif ($runs.Count -gt 0) {
    [void]$runs[$runs.Count - 1].rows.Add($line)
  }
}

# Pick the runs asked for, counting back from the latest
$last = $runs.Count - 1 - $Skip
$first = $last - $Sessions + 1
if ($first -lt 0 -or $last -lt 0) {
  Write-Error "The card only has $($runs.Count) bench-test runs"
  exit 1
}

# Collect fixes from those runs
$fixes = New-Object System.Collections.ArrayList
for ($r = $first; $r -le $last; $r++) {
  $columns = $runs[$r].columns
  $fixAt = [array]::IndexOf($columns, "gps_fix")
  $satsAt = [array]::IndexOf($columns, "gps_sats")
  $timeAt = [array]::IndexOf($columns, "utc")
  $latAt = [array]::IndexOf($columns, "lat")
  $lonAt = [array]::IndexOf($columns, "lon")
  $altAt = [array]::IndexOf($columns, "h_gps")
  if ($fixAt -lt 0 -or $latAt -lt 0) {
    continue
  }

  foreach ($row in $runs[$r].rows) {
    $f = $row.Split(",")
    if ($f.Count -ne $columns.Count -or $f[$fixAt] -ne "1" -or $f[$latAt] -eq "") {
      continue
    }
    [void]$fixes.Add([pscustomobject]@{
      lat = [double]$f[$latAt]
      lon = [double]$f[$lonAt]
      alt = [double]$f[$altAt]
      sats = [int]$f[$satsAt]
      utc = $f[$timeAt]
      run = $r + 1
    })
  }
}
if ($fixes.Count -eq 0) {
  Write-Error "No GPS fixes in the chosen runs"
  exit 1
}

# Average position and how far the fixes spread around it
$meanLat = ($fixes | Measure-Object lat -Average).Average
$meanLon = ($fixes | Measure-Object lon -Average).Average
$meanAlt = ($fixes | Measure-Object alt -Average).Average
$mPerDegLon = $M_PER_DEG_LON_EQUATOR * [math]::Cos($meanLat * [math]::PI / 180)
$distances = @($fixes | ForEach-Object {
  $dy = ($_.lat - $meanLat) * $M_PER_DEG_LAT
  $dx = ($_.lon - $meanLon) * $mPerDegLon
  [math]::Sqrt($dx * $dx + $dy * $dy)
} | Sort-Object)
$spreadIndex = [math]::Min($distances.Count - 1, [math]::Floor($distances.Count * $SPREAD_PERCENTILE))
$spread = $distances[$spreadIndex]
$maxSpread = $distances[$distances.Count - 1]
$sats = ($fixes | Measure-Object sats -Average).Average

# Points for the map
$points = ($fixes | ForEach-Object {
  "[{0},{1},'{2}',{3}]" -f $_.lat.ToString("F$COORD_DECIMALS"), $_.lon.ToString("F$COORD_DECIMALS"), $_.utc, $_.sats
}) -join ","
$summary = "{0} fixes from run(s) {1}-{2}, UTC {3} to {4}" -f $fixes.Count, ($first + 1), ($last + 1), $fixes[0].utc, $fixes[$fixes.Count - 1].utc
$spreadText = "95% of fixes within {0} m of the average, furthest {1} m, average {2} satellites" -f `
  $spread.ToString("F$METRE_DECIMALS"), $maxSpread.ToString("F$METRE_DECIMALS"), $sats.ToString("F$METRE_DECIMALS")

$html = @"
<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Payload GPS Map</title>
<link rel="stylesheet" href="https://cdnjs.cloudflare.com/ajax/libs/leaflet/1.9.4/leaflet.min.css">
<script src="https://cdnjs.cloudflare.com/ajax/libs/leaflet/1.9.4/leaflet.min.js"></script>
<style>
  html, body { margin: 0; height: 100%; font-family: system-ui, sans-serif; }
  #map { height: 100%; }
  #info { position: absolute; top: 12px; left: 56px; z-index: 1000; background: #fff; color: #111;
          padding: 10px 14px; border-radius: 8px; box-shadow: 0 2px 8px rgba(0,0,0,.25); max-width: 340px; font-size: 13px; line-height: 1.45; }
  #info b { font-size: 14px; }
</style>
</head>
<body>
<div id="map"></div>
<div id="info">
  <b>Payload position</b><br>
  $($meanLat.ToString("F$COORD_DECIMALS")), $($meanLon.ToString("F$COORD_DECIMALS"))<br>
  GPS altitude $($meanAlt.ToString("F$METRE_DECIMALS")) m<br>
  $spreadText<br>
  <span style="color:#555">$summary</span>
</div>
<script>
  const center = [$($meanLat.ToString("F$COORD_DECIMALS")), $($meanLon.ToString("F$COORD_DECIMALS"))];
  const map = L.map('map').setView(center, $MAP_ZOOM);
  L.tileLayer('https://tile.openstreetmap.org/{z}/{x}/{y}.png', {
    maxZoom: 19, attribution: '&copy; OpenStreetMap contributors'
  }).addTo(map);

  // Each GPS fix
  const points = [$points];
  for (const p of points) {
    L.circleMarker([p[0], p[1]], { radius: 3, color: '#2a6fdb', weight: 1, fillOpacity: 0.6 })
      .bindTooltip(p[2] + ' UTC, ' + p[3] + ' sats').addTo(map);
  }

  // Spread circle and the average position
  L.circle(center, { radius: $($spread.ToString("F$METRE_DECIMALS")), color: '#d9480f', weight: 2, fillOpacity: 0.08 }).addTo(map);
  L.marker(center).bindPopup('Average position').addTo(map);
</script>
</body>
</html>
"@
[IO.File]::WriteAllText($OUTPUT_FILE, $html)

Write-Host ("Average: {0}, {1}  altitude {2} m" -f $meanLat.ToString("F$COORD_DECIMALS"), $meanLon.ToString("F$COORD_DECIMALS"), $meanAlt.ToString("F$METRE_DECIMALS"))
Write-Host $spreadText
Write-Host $summary
Write-Host "Saved to $OUTPUT_FILE"

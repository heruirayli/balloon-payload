# Splits sd-readout.txt into the SD card's original files in sd-export/
# read-sd.ps1 runs this after every readout. Open the CSVs in the viewer app
# Run from the repo folder: powershell -ExecutionPolicy Bypass -File scripts/export-sd.ps1

$REPO_ROOT = Split-Path $PSScriptRoot -Parent # This script lives in scripts/
$INPUT_FILE = Join-Path $REPO_ROOT "sd-readout.txt"
$EXPORT_DIR = Join-Path $REPO_ROOT "sd-export"
$FILE_HEADER = '--- FILE /(.+?) \((\d+) bytes\) ---\r?\n' # Start marker written by sd-dump.ino
$FILE_END = "--- END FILE /"

if (-not (Test-Path $INPUT_FILE)) {
  Write-Error "No sd-readout.txt. Run scripts/read-sd.ps1 first"
  exit 1
}
$readout = [IO.File]::ReadAllText($INPUT_FILE)

# Start fresh so files deleted from the card don't linger
if (Test-Path $EXPORT_DIR) {
  Remove-Item (Join-Path $EXPORT_DIR "*") -Force
} else {
  New-Item -ItemType Directory $EXPORT_DIR | Out-Null
}

# Each file sits between its start marker and its end marker
$found = [regex]::Matches($readout, $FILE_HEADER)
foreach ($header in $found) {
  $name = $header.Groups[1].Value
  $expected = [int]$header.Groups[2].Value
  $start = $header.Index + $header.Length
  $end = $readout.IndexOf($FILE_END + $name, $start)
  if ($end -lt 0) {
    Write-Warning "$name has no end marker, skipped"
    continue
  }

  # Save it under its own name, flattening any folders
  $content = $readout.Substring($start, $end - $start)
  $outName = $name.Replace("/", "_")
  [IO.File]::WriteAllText((Join-Path $EXPORT_DIR $outName), $content)

  # Check nothing was lost on the way
  $actual = [Text.Encoding]::UTF8.GetByteCount($content)
  if ($actual -eq $expected) {
    Write-Host "$outName  $actual bytes, matches the card"
  } else {
    Write-Warning "$outName  $actual bytes, the card said $expected"
  }
}
Write-Host "Saved to $EXPORT_DIR"

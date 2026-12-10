# Reads the SD card through the Pico over USB, saves it to sd-readout.txt and splits it into sd-export/
# The Pico must be running tools/sd-dump/sd-dump.ino
# Run from the repo folder: powershell -ExecutionPolicy Bypass -File scripts/read-sd.ps1 [-Port COM3]

param(
  [string]$Port = ""
)

$PICO_USB_VID = "2E8A" # Raspberry Pi USB vendor ID
$USB_BAUD = 9600
$OPEN_TRIES = 40 # Attempts to open the port
$OPEN_RETRY_MS = 250
$READY_WAIT_S = 10 # Time to wait for the Pico to say it's ready
$READOUT_TIMEOUT_S = 300 # Longest a readout may take
$POLL_MS = 5 # Read often so Windows' serial buffer never overflows
$READ_BUFFER_BYTES = 4194304 # 4 MB serial buffer, a small one drops USB packets

$DUMP_COMMAND = "D"
$READY_TEXT = "# Send D to read out the SD card"
$START_TEXT = "=== SD READOUT ==="
$END_TEXT = "=== END SD READOUT ==="
$REPO_ROOT = Split-Path $PSScriptRoot -Parent # This script lives in scripts/
$OUTPUT_FILE = Join-Path $REPO_ROOT "sd-readout.txt"

# Find the Pico's port if none was given
if ($Port -eq "") {
  $device = Get-CimInstance Win32_PnPEntity |
    Where-Object { $_.PNPDeviceID -match "VID_$PICO_USB_VID" -and $_.Name -match "\(COM\d+\)" } |
    Select-Object -First 1
  if (-not $device) {
    Write-Error "No Pico found over USB. Plug it in, or pass -Port COMx"
    exit 1
  }
  $Port = [regex]::Match($device.Name, "COM\d+").Value
}
Write-Host "Using $Port"

# Open the port, it can take a moment after the Pico resets
$serial = New-Object System.IO.Ports.SerialPort $Port, $USB_BAUD
$serial.DtrEnable = $true
$serial.RtsEnable = $true
$serial.ReadBufferSize = $READ_BUFFER_BYTES
$opened = $false
for ($i = 0; $i -lt $OPEN_TRIES; $i++) {
  try {
    $serial.Open()
    $opened = $true
    break
  } catch {
    Start-Sleep -Milliseconds $OPEN_RETRY_MS
  }
}
if (-not $opened) {
  Write-Error "Could not open $Port. Close the Arduino serial monitor if it's open"
  exit 1
}

try {
  # Wait for the ready message
  $received = ""
  $deadline = (Get-Date).AddSeconds($READY_WAIT_S)
  while (-not $received.Contains($READY_TEXT)) {
    if ((Get-Date) -gt $deadline) {
      Write-Error "The Pico never said it was ready. Is tools/sd-dump/sd-dump.ino uploaded?"
      exit 1
    }
    $received += $serial.ReadExisting()
    Start-Sleep -Milliseconds $POLL_MS
  }

  # Ask for the readout and collect it
  $serial.Write($DUMP_COMMAND)
  $builder = New-Object System.Text.StringBuilder
  $deadline = (Get-Date).AddSeconds($READOUT_TIMEOUT_S)
  $tailLength = $END_TEXT.Length * 2 # Enough of the end to spot the end marker
  while ($true) {
    [void]$builder.Append($serial.ReadExisting())

    # Stop once the end marker has arrived
    $tailStart = [math]::Max(0, $builder.Length - $tailLength)
    if ($builder.ToString($tailStart, $builder.Length - $tailStart).Contains($END_TEXT)) {
      break
    }
    if ((Get-Date) -gt $deadline) {
      Write-Error "Readout didn't finish within $READOUT_TIMEOUT_S s"
      exit 1
    }
    Start-Sleep -Milliseconds $POLL_MS
  }
  $received = $builder.ToString()
} finally {
  $serial.Close()
}

# Keep only the readout itself
$start = $received.IndexOf($START_TEXT)
$end = $received.IndexOf($END_TEXT) + $END_TEXT.Length
$readout = $received.Substring($start, $end - $start)

# Save it with the time it was read
$header = "# SD card read through the Pico on " + (Get-Date -Format "yyyy-MM-dd HH:mm:ss") + "`r`n"
[IO.File]::WriteAllText($OUTPUT_FILE, $header + $readout + "`r`n")
Write-Host "Saved to $OUTPUT_FILE"

# Split it into the card's files in sd-export/, checking each file's size
& (Join-Path $PSScriptRoot "export-sd.ps1")

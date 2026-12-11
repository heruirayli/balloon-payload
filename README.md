# Balloon Payload

**[Payload Tracer demo](https://stanford-ssi.github.io/balloon-payload/)**: open it and click **Simulated flight**, or open your own `flight.csv`. Files stay in your browser and are never uploaded.

High-altitude balloon payload on a Raspberry Pi Pico 2 W. Logs position, pressure, temperature and orientation to SD every 4 s; sends a position report over Iridium (RockBLOCK) every 60 s.

## Hardware

| Part | Connection | Notes |
|---|---|---|
| Raspberry Pi Pico 2 W (RP2350) | USB | Main board |
| PA1616D GPS (MediaTek MT3333) | UART0, 9600 baud: Pico RX 1, TX 0 | Balloon mode set at start-up, works above 18 km |
| BMP390 pressure (internal) | I2C0, 0x77 | |
| BMP280 pressure (external) | I2C0, 0x76 | |
| BNO055 orientation | I2C0, 0x28 | Loads calibration from SD |
| RockBLOCK (Iridium SBD) | UART1, 19200 baud: Pico TX 8, RX 9 | Needs its own 5 V |
| SD card | SPI0: MISO 16, CS 17, SCK 18, MOSI 19 | |

I2C0 is SDA 4, SCL 5. I2C1 (SDA 6, SCL 7) is unused. GPS pin names in the code (`UART0_TX 1`, `UART0_RX 0`) are from the GPS's side, so the Pico receives on `UART0_TX`.

## Layout

```
balloon-payload/
├── balloon-payload.ino      Flight code
├── tools/
│   ├── bench-test/
│   │   └── bench-test.ino   Hardware check: logs every part, keeps going when parts fail
│   ├── bno-cal/
│   │   └── bno-cal.ino      BNO055 calibration, saves bno_cal.txt to SD
│   └── sd-dump/
│       └── sd-dump.ino      Sends SD files over USB
├── scripts/
│   ├── read-sd.ps1          Saves the SD card to sd-readout.txt through the Pico
│   ├── export-sd.ps1        Splits sd-readout.txt into the card's files in sd-export/
│   └── map-gps.ps1          Maps logged GPS fixes in gps-map.html
├── viewer/                  Payload Tracer: plays back a CSV on a map and in 2.5D
├── STYLE.md                 Code style rules
└── README.md
```

Arduino requires each sketch in a folder of the same name. Upload one at a time.

## Setup

1. Install the [Arduino IDE](https://www.arduino.cc/en/software) (2.x).
2. Add the Pico board package. In **File → Preferences → Additional boards manager URLs**, add:
   ```
   https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json
   ```
   Then install **Raspberry Pi Pico/RP2040/RP2350** by Earle Philhower in **Tools → Board → Boards Manager**.
3. Install these libraries in **Tools → Manage Libraries**. Their dependencies install with them.
   - **IridiumSBDi2c** (SparkFun). Not the older **Iridium SBD** library, which lacks `adjustStartupTimeout()`
   - **Adafruit BMP280 Library**
   - **Adafruit BMP3XX Library**
   - **Adafruit BNO055**
   - **Adafruit GPS Library**
4. Select **Tools → Board → Raspberry Pi Pico 2W** and the Pico's port in **Tools → Port**.

The Adafruit GPS library prints compiler warnings about `NMEA_data.h`. They come from the library and are harmless.

## Before a Flight

1. **Check the hardware.** Upload `tools/bench-test` and open the serial monitor at 9600 baud. Every 2 seconds it prints a status line such as:
   ```
   # SD:OK (12 rows)  BMPi:OK  BMPe:--  BNO:OK (cal 3333)  GPS: 2950 bytes, fix, 7 sats  RB:OK
   ```
   It also scans both I2C buses, names any pressure sensor that doesn't start, and shows how the GPS answered its setup commands. It never sends a RockBLOCK message, so it uses no credits.
2. **Calibrate the BNO055.** Upload `tools/bno-cal` and follow the hint on each line until it reads `3333`. It saves `bno_cal.txt` to the SD card, which the flight code loads at start-up. The BNO055 forgets its calibration whenever it loses power, so this file is what keeps it calibrated.
3. **Upload the flight code** (`balloon-payload.ino`).

## Flight Code

Waits 5 s, then starts SD, GPS, both pressure sensors, BNO055 and RockBLOCK in that order. Parts that fail are skipped; the rest keep logging.

- **Every 4 s:** reads all working sensors, appends a row to `flight.csv` and prints it over USB.
- **Every 60 s:** sends a frame over the RockBLOCK. The first message after start-up is the column list `T,LAT,LON,h,hi,he,Ti,Te,Pi,Pe,Q`.
- **RockBLOCK not answering:** LED on, retried every 60 s, logging continues.

### flight.csv

A header row is written at every start-up.

| Column | Meaning |
|---|---|
| `T` | Local time HHMMSS from GPS (UTC −7) |
| `LAT`, `LON` | Decimal degrees |
| `h_gps` | GPS altitude, m |
| `h_bmpi`, `h_bmpe` | Pressure altitude (internal, external), m, against 1013.25 hPa |
| `T_bmpi`, `T_bmpe` | Temperature, °C |
| `P_bmpi`, `P_bmpe` | Pressure, kPa |
| `RBQ` | RockBLOCK signal, 0–5 |
| `RB_status` | 0 not sending, -1 sending, 1 sent |
| `heading`, `roll`, `pitch` | BNO055 orientation, degrees |
| `ax`, `ay`, `az` | Acceleration incl. gravity, m/s² |
| `gx`, `gy`, `gz` | Rotation rate, °/s |
| `mx`, `my`, `mz` | Magnetic field, µT |
| `T_bno` | BNO055 temperature, °C |
| `BNO_cal` | Calibration digits (system, gyro, accel, mag); `3333` is full |

Missing values are `-1`, `0` or `nan` by column. GPS values hold their last fix until a new one.

## Reading the SD Card

No card reader needed:

1. Upload `tools/sd-dump`.
2. Close the serial monitor, then from the repo folder:
   ```powershell
   powershell -ExecutionPolicy Bypass -File scripts/read-sd.ps1
   ```
   Finds the Pico's port, saves every file to `sd-readout.txt`, then splits it into `sd-export/` (`flight.csv`, `bench.csv`, `bno_cal.txt`) and checks each file's size against the card.
3. To map bench-test GPS fixes:
   ```powershell
   powershell -ExecutionPolicy Bypass -File scripts/map-gps.ps1
   ```
   Open `gps-map.html` (tiles from OpenStreetMap).

All three outputs contain location data and are git-ignored.

## Payload Tracer

A React + TypeScript app in `viewer/` that plays back `flight.csv` or `bench.csv`: the path on a map, the climb and drift in a 2.5D view with the board's orientation, an altitude profile, and the flight measurements at the playback time (altitude, height above launch, vertical speed, pressure, temperature, position, heading, roll and pitch) in sections that fold away.

```powershell
cd viewer
npm install
npm run dev
```

Open http://127.0.0.1:5173 (or the [hosted demo](https://stanford-ssi.github.io/balloon-payload/)), then **Open CSV** (or drop a file) from `sd-export/`. Each power-on is a separate run; the one with the most GPS fixes opens first. **Simulated flight** loads a made-up launch for trying it out.

- **Playback:** Play / Pause (or Space), drag the slider or the altitude profile, 1×–300× speed.
- **Synced views:** the map and the 2.5D view always face the same way and show the ground at the same scale. Rotate either one (drag the 2.5D view, right-drag or Ctrl-drag the map) or zoom either one (scroll, or the map's + / −) and the other follows. The map's compass resets both to north. When a run opens, both zoom out far enough for the whole path to fit in each.
- **2.5D view:** **Height ×** exaggerates the climb, chosen automatically.
- **Performance:** the 2.5D view only redraws when something changes, playback redraws at most about 30 times a second, and the map and 3D code load only once a file is opened.
- Height comes from the pressure sensor when most fixes have it, otherwise GPS. One-off bad readings are left out.
- Map tiles load from OpenStreetMap.
- **Hosting:** every push to `master` that changes `viewer/` rebuilds the demo through `.github/workflows/pages.yml`. GitHub Pages must be set to deploy from GitHub Actions (Settings → Pages → Source).

## Known Issues

| Issue | Status |
|---|---|
| RockBLOCK never answers (error 5) | Neither serial line driven: no power, no ground, or not wired to GPIO 8/9 |
| External BMP280 missing at 0x76 | Nothing answers there; check hardware |
| `T` is UTC −7 (Pacific daylight) | An hour ahead in winter (UTC −8) |
| GPS fix drops indoors | Expected; test outdoors |
| Pressure altitude uses 1013.25 hPa | Set local sea-level pressure on launch day |
| Pressure altitude reads low above 11 km | The sensor libraries' formula only fits the lower atmosphere |
| BMP390's first reading after start-up is bogus (about 1574 m, 83.8 kPa) | Logged as is; Payload Tracer hides it |

## Contributing

Follow [STYLE.md](STYLE.md): braces on every conditional with the body on its own lines, no magic numbers, existing naming, short comments.

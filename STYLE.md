# Style Guide

## Braces and Conditionals

**1. Every `if`, `else`, `for` and `while` gets braces, with the body on its own lines.** No single-line conditionals. The opening brace stays at the end of the line, as in `void setup() {`. The body goes on the lines in between, and the closing brace gets its own line. `} else {` stays on one line.

Not allowed:

```cpp
if (err != ISBD_SUCCESS) msg.lastSigQ = 0;
else msg.lastSigQ = sigQ;

if (!GPS.fix) return;

} else Serial.println("GPS failed");
```

Write instead:

```cpp
// Keep the signal quality, 0 if the check failed
if (err != ISBD_SUCCESS) {
  msg.lastSigQ = 0;
} else {
  msg.lastSigQ = sigQ;
}
```

**2. Use `? :` only to pick between two simple values, and never nest it.** `(GPS.lat == 'S' ? -1 : 1)` is fine. A nested one such as `(attemptedSendFrame ? (sentFrame ? "1" : "-1") : "0")` becomes an `if` / `else`.

## Naming

**3. Sensor readings: `PART_quantity_unit`.** For example `BMPi_P_Pa`, `GPS_lat_deg`, `BMPe_T_degC`, `BMPi_h_m`.

**4. Functions: verb + part name in capitals.** For example `readBMPi()`, `readGPS()`, `writeSD()`, `sendRB()`, `startRB()`. A function that runs repeatedly ends in `Loop`, like `sensorLoop()`.

**5. Flags and timers.** "Is this part working?" flags are `usingPART`: `usingGPS`, `usingSD`, `usingBMPe`. Timers are `timer_part`: `timer_sensors`, `timer_rb`.

**6. Constants: `#define` in capitals, prefixed with the part or bus they belong to.** For example `I2C0_SDA`, `SPI0_SCK`, `UART1_TX`, `DELAY_RB_SEND`, `TIME_CORRECTION_HH`. Pins are grouped by bus with a blank line between groups. Names for times and physical quantities end in their unit, such as `_MS`, `_S` or `_PA`.

## Constants

**7. No magic numbers.** Every number in the code is a `#define` with a name that says what it is. This covers pins, I2C addresses, baud rates, delays and timeouts, unit conversions, physical constants, decimal places, sentinel values such as `-1` for "no reading", and time zone offsets. The only exceptions are `0` and `1` used for counting, indexing or starting values.

Not allowed:

```cpp
delay(5000);
bmpstatus = bmpe.begin(0x76);
RB_Serial.begin(19200);
msg.BMPi_h_m = 44330.0 * (1.0 - pow(bmpi.pressure / 101325.0, 0.1903));
+ String(GPS_lat_deg, 6) + ","
if (millis() - timer_sensors > DELAY_SENSORS * 1000) {
```

Write instead:

```cpp
#define SERIAL_WAIT_MS 5000 // Time to open the serial monitor
#define BMPE_ADDR 0x76 // External BMP280
#define RB_BAUD 19200
#define SEA_LEVEL_PRESSURE_PA 101325.0 // Standard atmosphere
#define BARO_ALT_SCALE_M 44330.0 // Barometric altitude formula
#define BARO_ALT_EXPONENT 0.1903 // Barometric altitude formula
#define SD_LATLON_DECIMALS 6 // Decimal places for lat / lon on SD
#define MS_PER_S 1000

delay(SERIAL_WAIT_MS);
bmpstatus = bmpe.begin(BMPE_ADDR);
RB_Serial.begin(RB_BAUD);
msg.BMPi_h_m = BARO_ALT_SCALE_M * (1.0 - pow(bmpi.pressure / SEA_LEVEL_PRESSURE_PA, BARO_ALT_EXPONENT));
+ String(GPS_lat_deg, SD_LATLON_DECIMALS) + ","
if (millis() - timer_sensors > DELAY_SENSORS * MS_PER_S) {
```

## Layout

**8. 2-space indents and spaces around operators.** Write `time_SS < 10`, not `time_SS<10`.

**9. One blank line between functions, three between sections.** Sections go in this order: includes, `#define`s, the struct, globals, read / write / send helpers, `setup()`, `loop()`, callbacks.

**10. Long expressions break before the operator, one item per line:**

```cpp
String output = ""
  + String(time_HHMM) + ","
  + String(GPS_lat_deg, SD_LATLON_DECIMALS) + ","
  + String(GPS_lon_deg, SD_LATLON_DECIMALS);
```

**11. Calls with many arguments put one argument per line, each with its own comment:**

```cpp
bmpe.setSampling(Adafruit_BMP280::MODE_NORMAL,     /* Operating Mode. */
                 Adafruit_BMP280::SAMPLING_X2,     /* Temp. oversampling */
                 Adafruit_BMP280::SAMPLING_X16,    /* Pressure oversampling */
                 Adafruit_BMP280::FILTER_X16,      /* Filtering. */
                 Adafruit_BMP280::STANDBY_MS_500); /* Standby time. */
```

## Comments

Comments are short and frequent, in the voice already used in the file.

**12. A short comment above each block inside a function.** Sentence case, a few words, no full stop: `// Starting SD Card`, `// Starting GPS`, `// Must run every time`.

**13. A trailing comment on any declaration whose meaning isn't obvious from its name:** `// Internal BMP`, `// 1 Hz update rate`. This includes `#define`s:

```cpp
#define DELAY_SENSORS 4 // Seconds between log rows
```

**14. Two warning styles.**

- All-caps notes for code that must not be changed: `// DO NOT TOUCH: This appears flipped, but is actually correct`.
- `// v v v v` and `// ^ ^ ^ ^` markers around a block meant to be switched off by commenting it out:

```cpp
// v v v v v v v v
// COMMENT TO IGNORE EXTERNAL BMP
...
// ^ ^ ^ ^ ^ ^ ^ ^
```

**15. No new comment styles.** No long multi-line explanation blocks and no `// ---------- Section ----------` headings. If something needs a long explanation, split it into short comments next to the lines they describe.

## Structure

**16. Don't duplicate code, and keep variables local.** Two functions that differ only in what they send become one function that takes it as an argument. Error codes such as `err` are declared inside the function that uses them. Unused variables are removed.

**17. Logging must never stop.** Anything that can wait more than about a second (RockBLOCK startup and sending, sensor retries, waiting for serial input) keeps calling `sensorLoop()` while it waits, as `ISBDCallback()` does.

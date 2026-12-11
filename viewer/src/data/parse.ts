import { FLIGHT_ROW_INTERVAL_S, MS_PER_S } from "../constants";
import type { Sample, Session } from "./types";

const FLIGHT_HEADER_START = "T,"; // flight.csv from balloon-payload.ino
const BENCH_HEADER_START = "ms,"; // bench.csv from bench-test.ino
const NO_FIX_COORD = 0; // flight.csv logs 0,0 before the first fix
const CLOCK_DIGITS = 6; // flight.csv time is HHMMSS without leading zeros
const CLOCK_HOURS_END = 2;
const CLOCK_MINUTES_END = 4;
const GPS_FIX = 1;

// Column names, flight.csv first, then bench.csv
const COLUMNS = {
  lat: ["LAT", "lat"],
  lon: ["LON", "lon"],
  altGps: ["h_gps"],
  altBaroInt: ["h_bmpi"],
  altBaroExt: ["h_bmpe"],
  pressureInt: ["P_bmpi", "P_bmpi_kPa"],
  pressureExt: ["P_bmpe", "P_bmpe_kPa"],
  tempInt: ["T_bmpi"],
  tempExt: ["T_bmpe"],
  heading: ["heading"],
  roll: ["roll"],
  pitch: ["pitch"],
  sats: ["gps_sats"],
  fix: ["gps_fix"],
  cal: ["BNO_cal", "bno_cal"],
  ms: ["ms"],
  clockFlight: ["T"],
  clockBench: ["utc"],
};

// A data row and its place in the run, counting damaged rows
interface Row {
  fields: string[];
  number: number;
}

// A number, or null for blanks and nan
function toNumber(text: string | undefined): number | null {
  if (text === undefined) {
    return null;
  }

  const trimmed = text.trim();
  if (trimmed === "" || trimmed.toLowerCase() === "nan") {
    return null;
  }
  const value = Number(trimmed);
  return Number.isFinite(value) ? value : null;
}

// Turns flight.csv's HHMMSS into hh:mm:ss
function flightClock(text: string): string {
  const digits = text.trim();
  if (digits === "" || Number(digits) === 0) {
    return "";
  }

  const padded = digits.padStart(CLOCK_DIGITS, "0");
  return (
    padded.slice(0, CLOCK_HOURS_END)
    + ":" + padded.slice(CLOCK_HOURS_END, CLOCK_MINUTES_END)
    + ":" + padded.slice(CLOCK_MINUTES_END, CLOCK_DIGITS)
  );
}

// Splits a CSV file into runs, one per header row
export function parseCsv(text: string): Session[] {
  const sessions: Session[] = [];
  let columns: string[] = [];
  let rows: Row[] = [];
  let skipped = 0;

  // Close the current run and start collecting the next
  const finish = () => {
    if (columns.length > 0 && rows.length > 0) {
      sessions.push(buildSession(columns, rows, skipped));
    }
    rows = [];
    skipped = 0;
  };

  for (const rawLine of text.split(/\r?\n/)) {
    const line = rawLine.trim();
    if (line === "") {
      continue;
    }

    // A header row starts a new run
    if (line.startsWith(FLIGHT_HEADER_START) || line.startsWith(BENCH_HEADER_START)) {
      finish();
      columns = line.split(",");
      continue;
    }
    if (columns.length === 0) {
      continue;
    }

    // Rows damaged in the readout have the wrong number of columns
    // They still count towards the row number, so the times after them stay right
    const fields = line.split(",");
    const number = rows.length + skipped;
    if (fields.length !== columns.length) {
      skipped++;
      continue;
    }
    rows.push({ fields, number });
  }
  finish();
  return sessions;
}

function buildSession(columns: string[], rows: Row[], skipped: number): Session {
  const kind = columns[0] === "ms" ? "bench" : "flight";

  // Finds the first matching column for a value
  const find = (names: string[]) => names.map((n) => columns.indexOf(n)).find((i) => i >= 0) ?? -1;
  const at = Object.fromEntries(Object.entries(COLUMNS).map(([key, names]) => [key, find(names)])) as Record<
    keyof typeof COLUMNS,
    number
  >;

  const firstMs = kind === "bench" ? toNumber(rows[0].fields[at.ms]) ?? 0 : 0;
  const samples: Sample[] = rows.map(({ fields: f, number }) => {
    const get = (index: number) => (index >= 0 ? toNumber(f[index]) : null);

    // Time since the run started
    let t = number * FLIGHT_ROW_INTERVAL_S;
    if (kind === "bench") {
      t = ((get(at.ms) ?? firstMs) - firstMs) / MS_PER_S;
    }

    // GPS position, only with a fix
    let lat = get(at.lat);
    let lon = get(at.lon);
    let hasFix = lat !== null && lon !== null && !(lat === NO_FIX_COORD && lon === NO_FIX_COORD);
    if (at.fix >= 0) {
      hasFix = hasFix && get(at.fix) === GPS_FIX;
    }
    if (!hasFix) {
      lat = null;
      lon = null;
    }

    // Pressure sensors, internal first, only when they read a real pressure
    const pInt = get(at.pressureInt);
    const pExt = get(at.pressureExt);
    const useInt = pInt !== null && pInt > 0;
    const useExt = !useInt && pExt !== null && pExt > 0;
    let altBaro: number | null = null;
    let pressure: number | null = null;
    let temp: number | null = null;
    if (useInt) {
      altBaro = get(at.altBaroInt);
      pressure = pInt;
      temp = get(at.tempInt);
    } else if (useExt) {
      altBaro = get(at.altBaroExt);
      pressure = pExt;
      temp = get(at.tempExt);
    }

    // GPS time as logged
    let clock = "";
    if (kind === "flight" && at.clockFlight >= 0) {
      clock = hasFix ? flightClock(f[at.clockFlight]) : "";
    } else if (at.clockBench >= 0) {
      clock = f[at.clockBench].trim();
    }

    return {
      t,
      clock,
      lat,
      lon,
      altGps_m: hasFix ? get(at.altGps) : null,
      altBaro_m: altBaro,
      pressure_kPa: pressure,
      temp_degC: temp,
      heading_deg: get(at.heading),
      roll_deg: get(at.roll),
      pitch_deg: get(at.pitch),
      sats: get(at.sats),
      cal: at.cal >= 0 ? f[at.cal].trim() : "",
    };
  });

  return {
    kind,
    samples,
    fixCount: samples.filter((s) => s.lat !== null).length,
    skippedRows: skipped,
  };
}

// The run worth showing first: most GPS fixes, latest on a tie
export function defaultSession(sessions: Session[]): number {
  let best = sessions.length - 1;
  sessions.forEach((s, i) => {
    if (s.fixCount >= sessions[best].fixCount) {
      best = i;
    }
  });
  return best;
}

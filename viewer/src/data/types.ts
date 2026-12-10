// One logged row, cleaned up. null means the value was missing or a placeholder
export interface Sample {
  t: number; // Seconds since the run started
  clock: string; // GPS time as hh:mm:ss, "" before the first fix
  lat: number | null;
  lon: number | null;
  altGps_m: number | null;
  altBaro_m: number | null; // Pressure altitude, internal sensor first
  pressure_kPa: number | null;
  temp_degC: number | null;
  heading_deg: number | null;
  roll_deg: number | null;
  pitch_deg: number | null;
  sats: number | null;
  cal: string; // BNO055 calibration digits, "" if not logged
}

// One power-on of the payload, from one header row to the next
export interface Session {
  kind: "flight" | "bench";
  samples: Sample[];
  fixCount: number; // Rows with a GPS position
  skippedRows: number; // Damaged rows that were left out
}

// A point of the travelled path, relative to the first GPS fix
export interface TrackPoint {
  t: number;
  lat: number;
  lon: number;
  east_m: number;
  north_m: number;
  height_m: number; // Above the start of the run
}

export interface Track {
  points: TrackPoint[];
  heightSource: "pressure" | "GPS";
  horizontalExtent_m: number; // Larger of the east and north spans
  maxHeight_m: number;
  center_m: { east: number; north: number };
}

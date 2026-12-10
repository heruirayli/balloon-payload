import { FLIGHT_ROW_INTERVAL_S, S_PER_HOUR, S_PER_MIN } from "../constants";

// A made-up flight in flight.csv format, for trying the viewer without real data
// Launch site, winds and timings are invented, not from any real flight

const LAUNCH_LAT = 36.75;
const LAUNCH_LON = -119.8;
const LAUNCH_ALT_M = 90;
const ASCENT_RATE_MPS = 5;
const BURST_ALT_M = 30000;
const DESCENT_RATE_GROUND_MPS = 5; // Under the parachute near the ground
const DESCENT_RATE_BURST_MPS = 40; // Just after the balloon bursts
const START_CLOCK_S = 9 * S_PER_HOUR; // 09:00:00 local

// Wind, strongest in a jet stream around 11 km
const WIND_BASE_MPS = 6;
const JET_PEAK_MPS = 30;
const JET_ALT_M = 11000;
const JET_WIDTH_M = 4000;
const WIND_NORTH_MPS = 3;
const WIND_TURN_M = 6000; // Altitude over which the north wind reverses

// Standard atmosphere
const SEA_LEVEL_KPA = 101.325;
const SEA_LEVEL_DEGC = 15;
const LAPSE_DEGC_PER_M = 0.0065;
const TROPOPAUSE_M = 11000;
const TROPOPAUSE_KPA = 22.632;
const TROPOPAUSE_DEGC = -56.5;
const STRATOSPHERE_WARMS_FROM_M = 20000;
const STRATOSPHERE_WARMING_DEGC_PER_M = 0.001;
const PRESSURE_SCALE = 2.25577e-5;
const PRESSURE_EXPONENT = 5.25588;
const STRATOSPHERE_DECAY_PER_M = 1.577e-4;
const BARO_SCALE_M = 44330; // Same formula as the sensor libraries
const BARO_EXPONENT = 0.1903;

// Motion of the payload under the balloon
const SPIN_DEG_PER_S = 3;
const SWING_ROLL_DEG = 8;
const SWING_PITCH_DEG = 6;
const SWING_ROLL_RAD_PER_S = 0.9;
const SWING_PITCH_RAD_PER_S = 1.3;
const BURST_TUMBLE_DEG = 40; // Extra swing right after burst
const TUMBLE_DECAY_S = 60;
const GRAVITY_MPS2 = 9.81;
const FIELD_UT = [22, 5, -42]; // Magnetic field, roughly mid-latitude

// Noise
const NOISE_GPS_M = 3;
const NOISE_BARO_M = 0.5;
const NOISE_SMALL = 0.05;
const RANDOM_SEED = 12345;
const LCG_MULTIPLIER = 1103515245;
const LCG_INCREMENT = 12345;
const LCG_MODULUS = 2147483648;
const DEG_PER_RAD = 180 / Math.PI;
const M_PER_DEG_LAT = 110574;
const M_PER_DEG_LON_EQUATOR = 111320;
const FULL_TURN_DEG = 360;
const RBQ_TYPICAL = 3;
const RB_NOT_SENDING = "0";
const CAL_FULL = "3333";
const MISSING_TEXT = "-1.00"; // What the payload logs for a sensor that isn't there
const MISSING_PRESSURE_TEXT = "-0.00";
const CSV_DECIMALS = 2;
const CSV_COORD_DECIMALS = 6;
const CLOCK_PART_DIGITS = 2;
const NOISE_SPAN = 2; // Stretches 0..1 to -1..1

const HEADER =
  "T,LAT,LON,h_gps,h_bmpi,h_bmpe,T_bmpi,T_bmpe,P_bmpi,P_bmpe,RBQ,RB_status,"
  + "heading,roll,pitch,ax,ay,az,gx,gy,gz,mx,my,mz,T_bno,BNO_cal";

function pressureAt(h: number): number {
  if (h < TROPOPAUSE_M) {
    return SEA_LEVEL_KPA * Math.pow(1 - PRESSURE_SCALE * h, PRESSURE_EXPONENT);
  }
  return TROPOPAUSE_KPA * Math.exp(-STRATOSPHERE_DECAY_PER_M * (h - TROPOPAUSE_M));
}

function temperatureAt(h: number): number {
  if (h < TROPOPAUSE_M) {
    return SEA_LEVEL_DEGC - LAPSE_DEGC_PER_M * h;
  }
  if (h < STRATOSPHERE_WARMS_FROM_M) {
    return TROPOPAUSE_DEGC;
  }
  return TROPOPAUSE_DEGC + STRATOSPHERE_WARMING_DEGC_PER_M * (h - STRATOSPHERE_WARMS_FROM_M);
}

// HHMMSS without leading zeros, as balloon-payload.ino writes it
function clockText(seconds: number): string {
  const h = Math.floor(seconds / S_PER_HOUR);
  const m = Math.floor((seconds % S_PER_HOUR) / S_PER_MIN);
  const s = Math.floor(seconds % S_PER_MIN);
  return String(h) + String(m).padStart(CLOCK_PART_DIGITS, "0") + String(s).padStart(CLOCK_PART_DIGITS, "0");
}

export function makeDemoCsv(): string {
  // Repeatable pseudo-random noise
  let seed = RANDOM_SEED;
  const noise = (size: number) => {
    seed = (seed * LCG_MULTIPLIER + LCG_INCREMENT) % LCG_MODULUS;
    return ((seed / LCG_MODULUS) * NOISE_SPAN - 1) * size;
  };

  const lines = [HEADER];
  let h = 0; // Height above the launch site
  let east = 0;
  let north = 0;
  let burstAt = -1;
  for (let t = 0; ; t += FLIGHT_ROW_INTERVAL_S) {
    // Climb to burst, then fall faster high up where the air is thin
    const ascending = burstAt < 0;
    if (ascending) {
      h += ASCENT_RATE_MPS * FLIGHT_ROW_INTERVAL_S;
      if (h >= BURST_ALT_M) {
        burstAt = t;
      }
    } else {
      const share = h / BURST_ALT_M;
      const rate = DESCENT_RATE_GROUND_MPS + (DESCENT_RATE_BURST_MPS - DESCENT_RATE_GROUND_MPS) * share * share;
      h -= rate * FLIGHT_ROW_INTERVAL_S;
    }
    if (h <= 0 && !ascending) {
      break;
    }

    // Drift with the wind
    const jet = Math.exp(-Math.pow((h - JET_ALT_M) / JET_WIDTH_M, 2));
    east += (WIND_BASE_MPS + JET_PEAK_MPS * jet) * FLIGHT_ROW_INTERVAL_S;
    north += WIND_NORTH_MPS * Math.cos(h / WIND_TURN_M) * FLIGHT_ROW_INTERVAL_S;
    const lat = LAUNCH_LAT + north / M_PER_DEG_LAT;
    const lon = LAUNCH_LON + east / (M_PER_DEG_LON_EQUATOR * Math.cos(LAUNCH_LAT / DEG_PER_RAD));

    // Air around the payload
    const altitude = LAUNCH_ALT_M + h;
    const pressure = pressureAt(altitude);
    const baroAlt = BARO_SCALE_M * (1 - Math.pow(pressure / SEA_LEVEL_KPA, BARO_EXPONENT)) + noise(NOISE_BARO_M);
    const temp = temperatureAt(altitude);

    // Spinning and swinging, more so just after burst
    const tumble = burstAt >= 0 ? BURST_TUMBLE_DEG * Math.exp(-(t - burstAt) / TUMBLE_DECAY_S) : 0;
    const heading = (t * SPIN_DEG_PER_S) % FULL_TURN_DEG;
    const roll = (SWING_ROLL_DEG + tumble) * Math.sin(t * SWING_ROLL_RAD_PER_S);
    const pitch = (SWING_PITCH_DEG + tumble) * Math.sin(t * SWING_PITCH_RAD_PER_S);

    const f2 = (x: number) => x.toFixed(CSV_DECIMALS);
    lines.push(
      [
        clockText(START_CLOCK_S + t),
        lat.toFixed(CSV_COORD_DECIMALS),
        lon.toFixed(CSV_COORD_DECIMALS),
        f2(altitude + noise(NOISE_GPS_M)),
        f2(baroAlt),
        MISSING_TEXT,
        f2(temp),
        MISSING_TEXT,
        f2(pressure),
        MISSING_PRESSURE_TEXT,
        String(RBQ_TYPICAL),
        RB_NOT_SENDING,
        f2(heading),
        f2(roll),
        f2(pitch),
        f2(noise(NOISE_SMALL)),
        f2(noise(NOISE_SMALL)),
        f2(GRAVITY_MPS2 + noise(NOISE_SMALL)),
        f2(noise(NOISE_SMALL)),
        f2(noise(NOISE_SMALL)),
        f2(SPIN_DEG_PER_S + noise(NOISE_SMALL)),
        ...FIELD_UT.map((v) => f2(v + noise(NOISE_SMALL))),
        f2(temp),
        CAL_FULL,
      ].join(","),
    );
  }
  return lines.join("\n");
}

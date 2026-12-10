import { S_PER_HOUR, S_PER_MIN } from "./constants";

const CLOCK_PART_DIGITS = 2;

// Seconds as h:mm:ss, or m:ss under an hour
export function formatDuration(seconds: number): string {
  const whole = Math.max(0, Math.floor(seconds));
  const h = Math.floor(whole / S_PER_HOUR);
  const m = Math.floor((whole % S_PER_HOUR) / S_PER_MIN);
  const s = whole % S_PER_MIN;
  const ss = String(s).padStart(CLOCK_PART_DIGITS, "0");
  if (h > 0) {
    return h + ":" + String(m).padStart(CLOCK_PART_DIGITS, "0") + ":" + ss;
  }
  return m + ":" + ss;
}

// A value with its unit, or a dash when missing
export function formatValue(value: number | null | undefined, decimals: number, unit = ""): string {
  if (value === null || value === undefined) {
    return "—";
  }
  return value.toFixed(decimals) + (unit ? " " + unit : "");
}

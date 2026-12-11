import { ASCENT_RATE_WINDOW_S, DEG_TO_RAD, MIN_TRACK_EXTENT_M } from "../constants";
import type { Sample, Session, Track, TrackPoint } from "./types";

const EARTH_RADIUS_M = 6371000;
const MAJORITY = 0.5; // Share of fixes that need a pressure altitude to use it
const SPIKE_WINDOW = 5; // Readings either side a reading is compared with
const SPIKE_LIMIT_M = 300; // Further than this from its neighbours is a bad reading

function median(values: number[]): number {
  const sorted = [...values].sort((a, b) => a - b);
  const mid = sorted.length >> 1;
  return sorted.length % 2 === 1 ? sorted[mid] : (sorted[mid - 1] + sorted[mid]) / 2;
}

// Marks altitudes far from their neighbours as bad readings
function isSpike(raw: (number | null)[]): boolean[] {
  return raw.map((h, i) => {
    if (h === null) {
      return false;
    }
    const near: number[] = [];
    for (let j = Math.max(0, i - SPIKE_WINDOW); j <= Math.min(raw.length - 1, i + SPIKE_WINDOW); j++) {
      const v = raw[j];
      if (j !== i && v !== null) {
        near.push(v);
      }
    }
    return near.length > 0 && Math.abs(h - median(near)) > SPIKE_LIMIT_M;
  });
}

// A copy of the run with one-off bad readings removed
// The BMP390's first reading after start-up is always far off
export function cleanSession(session: Session): Session {
  const badBaro = isSpike(session.samples.map((s) => s.altBaro_m));
  const badGps = isSpike(session.samples.map((s) => s.altGps_m));
  const samples = session.samples.map((s, i) => {
    const clean = { ...s };
    if (badBaro[i]) {
      clean.altBaro_m = null;
      clean.pressure_kPa = null;
      clean.temp_degC = null;
    }
    if (badGps[i]) {
      clean.altGps_m = null;
    }
    return clean;
  });
  return { ...session, samples };
}

// Altitude of each row from the chosen source
function altitudesOf(samples: Sample[], source: Track["heightSource"]): (number | null)[] {
  return samples.map((s) => (source === "pressure" ? s.altBaro_m : s.altGps_m));
}

// Starting height: the first reading left after cleanSession
function baseAltitude(altitudes: (number | null)[]): number {
  return altitudes.find((h): h is number => h !== null) ?? 0;
}

// Builds the travelled path from a run's GPS fixes
export function buildTrack(session: Session): Track {
  const fixes = session.samples.filter((s) => s.lat !== null && s.lon !== null);

  // Pressure altitude if most fixes have one. Without fixes, every row counts, so a run
  // with a working pressure sensor and no GPS still has an altitude
  const judged = fixes.length > 0 ? fixes : session.samples;
  const withBaro = judged.filter((s) => s.altBaro_m !== null).length;
  const heightSource = judged.length > 0 && withBaro / judged.length >= MAJORITY ? "pressure" : "GPS";

  const points: TrackPoint[] = [];
  if (fixes.length === 0) {
    return {
      points,
      heightSource,
      horizontalExtent_m: MIN_TRACK_EXTENT_M,
      maxHeight_m: 0,
      center_m: { east: 0, north: 0 },
    };
  }

  // Positions relative to the first fix
  const originLat = fixes[0].lat as number;
  const originLon = fixes[0].lon as number;
  const cosLat = Math.cos(originLat * DEG_TO_RAD);
  const altitudes = altitudesOf(session.samples, heightSource);
  const base = baseAltitude(altitudes);
  let lastHeight = 0;
  session.samples.forEach((s, i) => {
    if (s.lat === null || s.lon === null) {
      return;
    }
    const lat = s.lat;
    const lon = s.lon;
    const altitude = altitudes[i];

    // Keep the last height through a gap in the chosen source
    if (altitude !== null) {
      lastHeight = altitude - base;
    }
    points.push({
      t: s.t,
      lat,
      lon,
      east_m: (lon - originLon) * DEG_TO_RAD * EARTH_RADIUS_M * cosLat,
      north_m: (lat - originLat) * DEG_TO_RAD * EARTH_RADIUS_M,
      height_m: lastHeight,
    });
  });

  // Size of the track, for fitting it into the 2.5D scene
  const span = (values: number[]) => Math.max(...values) - Math.min(...values);
  const easts = points.map((p) => p.east_m);
  const norths = points.map((p) => p.north_m);
  return {
    points,
    heightSource,
    horizontalExtent_m: Math.max(span(easts), span(norths), MIN_TRACK_EXTENT_M),
    maxHeight_m: Math.max(0, ...points.map((p) => p.height_m)),
    center_m: {
      east: (Math.max(...easts) + Math.min(...easts)) / 2,
      north: (Math.max(...norths) + Math.min(...norths)) / 2,
    },
  };
}

// Index of the last item with t at or before time, -1 if none
export function indexAt<T extends { t: number }>(items: T[], time: number): number {
  let low = 0;
  let high = items.length - 1;
  let found = -1;
  while (low <= high) {
    const mid = (low + high) >> 1;
    if (items[mid].t <= time) {
      found = mid;
      low = mid + 1;
    } else {
      high = mid - 1;
    }
  }
  return found;
}

// Position at a moment, blended between the fixes either side
export function pointAt(points: TrackPoint[], time: number): TrackPoint | null {
  const i = indexAt(points, time);
  if (i < 0) {
    return points.length > 0 ? points[0] : null;
  }
  if (i === points.length - 1) {
    return points[i];
  }

  const a = points[i];
  const b = points[i + 1];
  const share = (time - a.t) / (b.t - a.t || 1);
  const mix = (x: number, y: number) => x + (y - x) * share;
  return {
    t: time,
    lat: mix(a.lat, b.lat),
    lon: mix(a.lon, b.lon),
    east_m: mix(a.east_m, b.east_m),
    north_m: mix(a.north_m, b.north_m),
    height_m: mix(a.height_m, b.height_m),
  };
}

// Altitude over time for the profile chart, from the same source as the track
export function altitudeSeries(session: Session, source: Track["heightSource"]): { t: number; h: number }[] {
  const altitudes = altitudesOf(session.samples, source);
  return session.samples
    .map((s, i) => ({ t: s.t, h: altitudes[i] }))
    .filter((p): p is { t: number; h: number } => p.h !== null);
}

// Vertical speed over the last few seconds, m/s
export function ascentRate(series: { t: number; h: number }[], time: number): number | null {
  const now = indexAt(series, time);
  const before = indexAt(series, time - ASCENT_RATE_WINDOW_S);
  if (now < 0 || before < 0 || now === before) {
    return null;
  }
  return (series[now].h - series[before].h) / (series[now].t - series[before].t);
}

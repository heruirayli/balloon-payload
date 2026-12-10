import {
  BEARING_EPSILON_DEG,
  DEG_TO_RAD,
  EARTH_CIRCUMFERENCE_M,
  FULL_TURN_DEG,
  HALF_TURN_DEG,
  MAP_WORLD_PX,
  SCALE_EPSILON,
} from "./constants";

// The map and the 2.5D view share two things:
// bearing, degrees clockwise from north at the top of the screen,
// and scale, metres of ground per screen pixel

// Keeps a bearing between -180 and 180
export function normalizeBearing(deg: number): number {
  const wrapped = (((deg + HALF_TURN_DEG) % FULL_TURN_DEG) + FULL_TURN_DEG) % FULL_TURN_DEG;
  return wrapped - HALF_TURN_DEG;
}

// True when two bearings point the same way
export function sameBearing(a: number, b: number): boolean {
  return Math.abs(normalizeBearing(a - b)) < BEARING_EPSILON_DEG;
}

// True when two scales are the same, give or take a fraction of a percent
export function sameScale(a: number, b: number): boolean {
  return Math.abs(Math.log(a / b)) < SCALE_EPSILON;
}

// Metres per pixel of a map zoom level at a latitude
export function metresPerPixel(zoom: number, lat: number): number {
  return (EARTH_CIRCUMFERENCE_M * Math.cos(lat * DEG_TO_RAD)) / (MAP_WORLD_PX * Math.pow(2, zoom));
}

// Map zoom level that shows a given metres per pixel at a latitude
export function zoomFor(mpp: number, lat: number): number {
  return Math.log2((EARTH_CIRCUMFERENCE_M * Math.cos(lat * DEG_TO_RAD)) / (MAP_WORLD_PX * mpp));
}

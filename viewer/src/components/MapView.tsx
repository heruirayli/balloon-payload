import { useEffect, useRef, useState } from "react";
import maplibregl, { type GeoJSONSource, type StyleSpecification } from "maplibre-gl";
import "maplibre-gl/dist/maplibre-gl.css";
import {
  COLOR_ACCENT,
  COLOR_MARKER_BORDER,
  COLOR_TRACK,
  MAP_ATTRIBUTION,
  MAP_FIT_PADDING_PX,
  MAP_MARKER_BORDER_PX,
  MAP_MARKER_RADIUS_PX,
  MAP_MAX_ZOOM,
  MAP_PAN_MS,
  MAP_TILE_SIZE_PX,
  MAP_TILE_URL,
  MAP_TRACK_WEIGHT_PX,
  MAP_TRAVELLED_WEIGHT_PX,
  USER_INPUT_WINDOW_MS,
} from "../constants";
import { metresPerPixel, sameBearing, sameScale, zoomFor } from "../sync";
import { indexAt, pointAt } from "../data/track";
import type { Track } from "../data/types";

interface Props {
  track: Track;
  time: number;
  bearing: number;
  onBearing: (bearing: number) => void;
  scale: number | null; // Metres per pixel shared with the 2.5D view
  onScale: (mpp: number, fitting: boolean) => void;
}

// Metres per pixel the map shows now
function mapScale(m: maplibregl.Map): number {
  return metresPerPixel(m.getZoom(), m.getCenter().lat);
}

// OpenStreetMap tiles, drawn by the GPU
const STYLE: StyleSpecification = {
  version: 8,
  sources: {
    osm: {
      type: "raster",
      tiles: [MAP_TILE_URL],
      tileSize: MAP_TILE_SIZE_PX,
      maxzoom: MAP_MAX_ZOOM,
      attribution: MAP_ATTRIBUTION,
    },
  },
  layers: [{ id: "osm", type: "raster", source: "osm" }],
};

type Coord = [number, number];

const line = (coords: Coord[]) => ({
  type: "Feature" as const,
  properties: {},
  geometry: { type: "LineString" as const, coordinates: coords },
});

const point = (coord: Coord) => ({
  type: "Feature" as const,
  properties: {},
  geometry: { type: "Point" as const, coordinates: coord },
});

// The travelled path on a map that rotates and zooms with the 2.5D view
export function MapView({ track, time, bearing, onBearing, scale, onScale }: Props) {
  const box = useRef<HTMLDivElement>(null);
  const map = useRef<maplibregl.Map | null>(null);
  const shownUpTo = useRef(-1); // Last fix drawn on the travelled path
  const onBearingRef = useRef(onBearing);
  const onScaleRef = useRef(onScale);
  const [ready, setReady] = useState(false);
  onBearingRef.current = onBearing;
  onScaleRef.current = onScale;

  // Create the map once
  useEffect(() => {
    if (!box.current) {
      return;
    }
    const m = new maplibregl.Map({
      container: box.current,
      style: STYLE,
      center: [0, 0],
      zoom: 1,
      bearing,
      maxPitch: 0,
      pitchWithRotate: false,
      touchPitch: false,
      attributionControl: { compact: true },
    });
    m.addControl(new maplibregl.NavigationControl({ visualizePitch: false }), "top-left");

    // Track layers: whole path, travelled part, payload marker
    m.on("load", () => {
      m.addSource("full", { type: "geojson", data: line([]) });
      m.addSource("travelled", { type: "geojson", data: line([]) });
      m.addSource("marker", { type: "geojson", data: point([0, 0]) });
      m.addLayer({
        id: "full",
        type: "line",
        source: "full",
        paint: { "line-color": COLOR_TRACK, "line-width": MAP_TRACK_WEIGHT_PX },
      });
      m.addLayer({
        id: "travelled",
        type: "line",
        source: "travelled",
        paint: { "line-color": COLOR_ACCENT, "line-width": MAP_TRAVELLED_WEIGHT_PX },
      });
      m.addLayer({
        id: "marker",
        type: "circle",
        source: "marker",
        paint: {
          "circle-radius": MAP_MARKER_RADIUS_PX,
          "circle-color": COLOR_ACCENT,
          "circle-stroke-color": COLOR_MARKER_BORDER,
          "circle-stroke-width": MAP_MARKER_BORDER_PX,
        },
      });
      setReady(true);
    });

    // Tell the 2.5D view when the user turns or zooms the map
    // MapLibre doesn't reliably mark scroll zooms as the user's, so watch for real input on the map
    // instead. Changes copied from the 2.5D view never come with input here, so they don't echo back
    const container = box.current;
    let lastInput = 0;
    let pointerDown = false;
    const markInput = () => {
      lastInput = performance.now();
    };
    const onPointerDown = () => {
      pointerDown = true;
      markInput();
    };
    const onPointerUp = () => {
      pointerDown = false;
      markInput();
    };
    const inputEvents = ["wheel", "touchstart", "keydown", "click"];
    inputEvents.forEach((name) => container.addEventListener(name, markInput, { passive: true }));
    container.addEventListener("pointerdown", onPointerDown);
    window.addEventListener("pointerup", onPointerUp);
    const byUser = () => pointerDown || performance.now() - lastInput < USER_INPUT_WINDOW_MS;

    m.on("rotate", () => {
      if (byUser()) {
        onBearingRef.current(m.getBearing());
      }
    });
    m.on("zoom", () => {
      if (byUser()) {
        onScaleRef.current(mapScale(m), false);
      }
    });

    map.current = m;
    return () => {
      inputEvents.forEach((name) => container.removeEventListener(name, markInput));
      container.removeEventListener("pointerdown", onPointerDown);
      window.removeEventListener("pointerup", onPointerUp);
      m.remove();
      map.current = null;
      setReady(false);
    };
  }, []); // The starting bearing only matters once

  // A track layer's data, or nothing while the map is still setting up
  const source = (id: string) => map.current?.getSource(id) as GeoJSONSource | undefined;

  // Draw the whole path when a new run is loaded
  useEffect(() => {
    const m = map.current;
    const full = source("full");
    const travelled = source("travelled");
    if (!m || !ready || !full || !travelled) {
      return;
    }
    const coords = track.points.map((p): Coord => [p.lon, p.lat]);
    full.setData(line(coords));
    travelled.setData(line([]));
    shownUpTo.current = -1;
    if (coords.length === 0) {
      return;
    }

    const bounds = coords.reduce((b, c) => b.extend(c), new maplibregl.LngLatBounds(coords[0], coords[0]));
    m.fitBounds(bounds, { padding: MAP_FIT_PADDING_PX, maxZoom: MAP_MAX_ZOOM, bearing: m.getBearing(), duration: 0 });

    // Say how far out the map needs to be to show the whole path
    onScaleRef.current(mapScale(m), true);
  }, [track, ready]);

  // Zoom with the 2.5D view
  useEffect(() => {
    const m = map.current;
    if (m && ready && scale !== null && !sameScale(mapScale(m), scale)) {
      m.setZoom(zoomFor(scale, m.getCenter().lat));
    }
  }, [scale, ready]);

  // Move the marker, and grow the travelled path when a new fix is passed
  useEffect(() => {
    const m = map.current;
    const marker = source("marker");
    const travelled = source("travelled");
    const current = pointAt(track.points, time);
    if (!m || !ready || !marker || !travelled || !current) {
      return;
    }
    const here: Coord = [current.lon, current.lat];
    marker.setData(point(here));

    const upTo = indexAt(track.points, time);
    if (upTo !== shownUpTo.current) {
      shownUpTo.current = upTo;
      const coords = track.points.slice(0, upTo + 1).map((p): Coord => [p.lon, p.lat]);
      travelled.setData(line(coords));
    }

    // Follow the payload when it leaves the view
    if (!m.getBounds().contains(here)) {
      m.easeTo({ center: here, duration: MAP_PAN_MS });
    }
  }, [track, time, ready]);

  // Turn with the 2.5D view
  useEffect(() => {
    const m = map.current;
    if (m && !sameBearing(m.getBearing(), bearing)) {
      m.setBearing(bearing);
    }
  }, [bearing]);

  return (
    <div className="panel">
      {/* Inline position, since MapLibre's stylesheet resets the container to relative */}
      <div ref={box} style={{ position: "absolute", inset: 0 }} />
      {track.points.length === 0 && <div className="overlay">No GPS fixes in this run</div>}
    </div>
  );
}

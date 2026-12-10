import { useEffect, useRef } from "react";
import L from "leaflet";
import "leaflet/dist/leaflet.css";
import {
  COLOR_ACCENT,
  COLOR_MARKER_BORDER,
  COLOR_TRACK,
  MAP_ATTRIBUTION,
  MAP_FIT_PADDING_PX,
  MAP_MARKER_BORDER_PX,
  MAP_MARKER_RADIUS_PX,
  MAP_MAX_ZOOM,
  MAP_TILE_URL,
  MAP_TRACK_WEIGHT_PX,
  MAP_TRAVELLED_WEIGHT_PX,
} from "../constants";
import { indexAt, pointAt } from "../data/track";
import type { Track } from "../data/types";

interface Props {
  track: Track;
  time: number;
}

// The travelled path on an OpenStreetMap map, with the payload's position at the playback time
export function MapView({ track, time }: Props) {
  const box = useRef<HTMLDivElement>(null);
  const map = useRef<L.Map | null>(null);
  const travelled = useRef<L.Polyline | null>(null);
  const marker = useRef<L.CircleMarker | null>(null);
  const layers = useRef<L.LayerGroup | null>(null);

  // Create the map once
  useEffect(() => {
    if (!box.current) {
      return;
    }
    const m = L.map(box.current, { zoomControl: true, attributionControl: true });
    L.tileLayer(MAP_TILE_URL, { maxZoom: MAP_MAX_ZOOM, attribution: MAP_ATTRIBUTION }).addTo(m);
    layers.current = L.layerGroup().addTo(m);
    map.current = m;

    // Keep the tiles filling the box when the layout changes
    const resize = new ResizeObserver(() => m.invalidateSize());
    resize.observe(box.current);
    return () => {
      resize.disconnect();
      m.remove();
      map.current = null;
    };
  }, []);

  // Draw the whole path when a new run is loaded
  useEffect(() => {
    const m = map.current;
    const group = layers.current;
    if (!m || !group) {
      return;
    }
    group.clearLayers();
    if (track.points.length === 0) {
      return;
    }

    const all = track.points.map((p) => L.latLng(p.lat, p.lon));
    L.polyline(all, { color: COLOR_TRACK, weight: MAP_TRACK_WEIGHT_PX }).addTo(group);
    travelled.current = L.polyline([], { color: COLOR_ACCENT, weight: MAP_TRAVELLED_WEIGHT_PX }).addTo(group);
    marker.current = L.circleMarker(all[0], {
      radius: MAP_MARKER_RADIUS_PX,
      color: COLOR_MARKER_BORDER,
      weight: MAP_MARKER_BORDER_PX,
      fillColor: COLOR_ACCENT,
      fillOpacity: 1,
    }).addTo(group);
    m.fitBounds(L.latLngBounds(all), { padding: [MAP_FIT_PADDING_PX, MAP_FIT_PADDING_PX], maxZoom: MAP_MAX_ZOOM });
  }, [track]);

  // Move the marker and grow the travelled path with the playback time
  useEffect(() => {
    const m = map.current;
    const current = pointAt(track.points, time);
    if (!m || !current || !travelled.current || !marker.current) {
      return;
    }

    const upTo = indexAt(track.points, time);
    const path = track.points.slice(0, upTo + 1).map((p) => L.latLng(p.lat, p.lon));
    path.push(L.latLng(current.lat, current.lon));
    travelled.current.setLatLngs(path);
    marker.current.setLatLng([current.lat, current.lon]);

    // Follow the payload when it leaves the view
    if (!m.getBounds().contains([current.lat, current.lon])) {
      m.panTo([current.lat, current.lon]);
    }
  }, [track, time]);

  return (
    <div className="panel">
      <div ref={box} className="fill" />
      {track.points.length === 0 && <div className="overlay">No GPS fixes in this run</div>}
    </div>
  );
}

import { useEffect, useLayoutEffect, useMemo, useRef, useState } from "react";
import { Canvas, useThree } from "@react-three/fiber";
import { OrbitControls } from "@react-three/drei";
import type { OrbitControls as OrbitControlsImpl } from "three-stdlib";
import { BufferAttribute, BufferGeometry, Euler, Line, LineBasicMaterial, OrthographicCamera } from "three";
import {
  CAMERA_DEPTH,
  CAMERA_HEIGHT_SHARE,
  COLOR_ACCENT,
  COLOR_GRID,
  COLOR_PCB,
  COLOR_SHADOW,
  COLOR_TRACK,
  DEG_TO_RAD,
  GRID_DIVISIONS,
  GRID_SIZE_SHARE,
  HEIGHT_SCALES,
  LIGHT_AMBIENT,
  LIGHT_SUN,
  MAX_PIXEL_RATIO,
  MAX_POLAR_RAD,
  MIN_TRACK_EXTENT_M,
  PCB_SIZE,
  SCENE_FIT_MARGIN,
  SCENE_SIZE,
  SUN_POSITION,
} from "../constants";
import { normalizeBearing, sameBearing, sameScale } from "../sync";
import { indexAt, pointAt } from "../data/track";
import type { Sample, Track, TrackPoint } from "../data/types";

const XYZ = 3; // Numbers per point in a position buffer
const DROP_POINTS = 2;

interface Props {
  track: Track;
  time: number;
  sample: Sample | null;
  bearing: number;
  onBearing: (bearing: number) => void;
  scale: number | null; // Metres per pixel shared with the map
  onScale: (mpp: number, fitting: boolean) => void;
}

// Largest height exaggeration that keeps the climb no taller than the drift is wide
function autoHeightScale(track: Track): number {
  const fitting = HEIGHT_SCALES.filter((s) => track.maxHeight_m * s <= track.horizontalExtent_m);
  return fitting.length > 0 ? fitting[fitting.length - 1] : HEIGHT_SCALES[0];
}

// A plain one-pixel line, much lighter than wide lines
function makeLine(points: number, color: string): Line {
  const geometry = new BufferGeometry();
  geometry.setAttribute("position", new BufferAttribute(new Float32Array(points * XYZ), XYZ));
  return new Line(geometry, new LineBasicMaterial({ color }));
}

function disposeLine(l: Line) {
  l.geometry.dispose();
  (l.material as LineBasicMaterial).dispose();
}

interface ZoomProps {
  track: Track;
  unitsPerMetre: number;
  scale: number | null;
  onScale: (mpp: number, fitting: boolean) => void;
}

// Says how far out the view needs to be when a run opens, then follows the shared zoom
// The orthographic camera's zoom is pixels per scene unit
function SyncedZoom({ track, unitsPerMetre, scale, onScale }: ZoomProps) {
  const { camera, size, invalidate } = useThree();
  const fittedTrack = useRef<Track | null>(null);

  // Once per run, as soon as the panel has a size
  useEffect(() => {
    if (fittedTrack.current === track || size.width === 0 || size.height === 0) {
      return;
    }
    fittedTrack.current = track;
    const fitZoom = Math.min(size.width, size.height) / (SCENE_SIZE * SCENE_FIT_MARGIN);
    onScale(1 / (fitZoom * unitsPerMetre), true);
  }, [track, size, unitsPerMetre, onScale]);

  // Match the map's metres per pixel
  useEffect(() => {
    if (scale === null) {
      return;
    }
    const ortho = camera as OrthographicCamera;
    const zoom = 1 / (scale * unitsPerMetre);
    if (!sameScale(ortho.zoom, zoom)) {
      ortho.zoom = zoom;
      ortho.updateProjectionMatrix();
      invalidate();
    }
  }, [scale, unitsPerMetre, camera, invalidate]);
  return null;
}

interface Lines {
  full: Line;
  shadow: Line;
  travelled: Line;
  drop: Line;
  fullArr: Float32Array;
}

// Updates the travelled path and the drop line in place, without new arrays, then redraws once
function LiveLines({ lines, upTo, here }: { lines: Lines; upTo: number; here: [number, number, number] | null }) {
  const { invalidate } = useThree();
  useLayoutEffect(() => {
    const travelledAttr = lines.travelled.geometry.getAttribute("position") as BufferAttribute;
    const dropAttr = lines.drop.geometry.getAttribute("position") as BufferAttribute;
    if (!here) {
      lines.travelled.geometry.setDrawRange(0, 0);
      lines.drop.geometry.setDrawRange(0, 0);
      invalidate();
      return;
    }

    // Passed fixes, then the blended current point
    const arr = travelledAttr.array as Float32Array;
    arr.set(lines.fullArr.subarray(0, (upTo + 1) * XYZ));
    arr.set(here, (upTo + 1) * XYZ);
    travelledAttr.needsUpdate = true;
    lines.travelled.geometry.setDrawRange(0, upTo + DROP_POINTS);

    // Line straight down to the ground
    const dropArr = dropAttr.array as Float32Array;
    dropArr.set(here, 0);
    dropArr.set([here[0], 0, here[2]], XYZ);
    dropAttr.needsUpdate = true;
    lines.drop.geometry.setDrawRange(0, DROP_POINTS);
    invalidate();
  }, [lines, upTo, here, invalidate]);

  return (
    <>
      <primitive object={lines.full} />
      <primitive object={lines.shadow} />
      <primitive object={lines.travelled} />
      <primitive object={lines.drop} />
    </>
  );
}

interface ControlProps {
  target: [number, number, number];
  bearing: number;
  onBearing: (b: number) => void;
  unitsPerMetre: number;
  onScale: (mpp: number, fitting: boolean) => void;
}

// Orbit controls that turn with the map, and turn and zoom the map when used
function SyncedControls({ target, bearing, onBearing, unitsPerMetre, onScale }: ControlProps) {
  const controls = useRef<OrbitControlsImpl>(null);
  const dragging = useRef(false);
  const { invalidate } = useThree();

  // Follow the map's bearing. Azimuth is the negative of the bearing
  useEffect(() => {
    const c = controls.current;
    if (!c) {
      return;
    }
    const current = normalizeBearing(-c.getAzimuthalAngle() / DEG_TO_RAD);
    if (!sameBearing(current, bearing)) {
      c.setAzimuthalAngle(-bearing * DEG_TO_RAD);
      c.update();
      invalidate();
    }
  }, [bearing, invalidate]);

  return (
    <OrbitControls
      ref={controls}
      target={target}
      maxPolarAngle={MAX_POLAR_RAD}
      enableDamping={false}
      onStart={() => {
        dragging.current = true;
      }}
      onEnd={() => {
        dragging.current = false;
      }}
      onChange={() => {
        const c = controls.current;
        if (c && dragging.current) {
          onBearing(normalizeBearing(-c.getAzimuthalAngle() / DEG_TO_RAD));
          onScale(1 / ((c.object as OrthographicCamera).zoom * unitsPerMetre), false);
        }
      }}
    />
  );
}

// The travelled path in a 2.5D view: height above the start, drift east and north
// It only redraws when something changes, so it costs nothing while idle
export function Scene3D({ track, time, sample, bearing, onBearing, scale, onScale }: Props) {
  const [heightScale, setHeightScale] = useState(() => autoHeightScale(track));
  useEffect(() => setHeightScale(autoHeightScale(track)), [track]);

  const extent = Math.max(track.horizontalExtent_m, track.maxHeight_m * heightScale, MIN_TRACK_EXTENT_M);
  const unitsPerMetre = SCENE_SIZE / extent;
  const top = track.maxHeight_m * heightScale * unitsPerMetre;
  const target = useMemo<[number, number, number]>(() => [0, top / 2, 0], [top]);

  // Scene position of a track point, east is x, up is y, north is -z
  const toScene = (p: TrackPoint, onGround = false): [number, number, number] => [
    (p.east_m - track.center_m.east) * unitsPerMetre,
    onGround ? 0 : p.height_m * heightScale * unitsPerMetre,
    -(p.north_m - track.center_m.north) * unitsPerMetre,
  ];

  // Fixed buffers for this run: whole path, its shadow, and room for the travelled part
  const lines = useMemo<Lines>(() => {
    const n = track.points.length;
    const full = makeLine(n, COLOR_TRACK);
    const shadow = makeLine(n, COLOR_SHADOW);
    const travelled = makeLine(n + 1, COLOR_ACCENT);
    const drop = makeLine(DROP_POINTS, COLOR_TRACK);
    const fullArr = full.geometry.getAttribute("position").array as Float32Array;
    const shadowArr = shadow.geometry.getAttribute("position").array as Float32Array;
    track.points.forEach((p, i) => {
      fullArr.set(toScene(p), i * XYZ);
      shadowArr.set(toScene(p, true), i * XYZ);
    });
    full.geometry.computeBoundingSphere();
    shadow.geometry.computeBoundingSphere();
    travelled.frustumCulled = false;
    drop.frustumCulled = false;
    return { full, shadow, travelled, drop, fullArr };
  }, [track, unitsPerMetre, heightScale]);
  useEffect(
    () => () => [lines.full, lines.shadow, lines.travelled, lines.drop].forEach(disposeLine),
    [lines],
  );

  // Current position, blended between fixes
  const current = pointAt(track.points, time);
  const here = current ? toScene(current) : null;
  const upTo = indexAt(track.points, time);

  // Board orientation from the BNO055, heading turns about the vertical
  const rotation = useMemo(
    () =>
      new Euler(
        (sample?.pitch_deg ?? 0) * DEG_TO_RAD,
        -(sample?.heading_deg ?? 0) * DEG_TO_RAD,
        -(sample?.roll_deg ?? 0) * DEG_TO_RAD,
        "YXZ",
      ),
    [sample],
  );

  return (
    <div className="panel">
      <Canvas
        orthographic
        frameloop="demand"
        dpr={[1, MAX_PIXEL_RATIO]}
        camera={{
          position: [0, SCENE_SIZE * CAMERA_HEIGHT_SHARE, SCENE_SIZE],
          near: -CAMERA_DEPTH,
          far: CAMERA_DEPTH,
        }}
        className="fill"
      >
        <SyncedZoom track={track} unitsPerMetre={unitsPerMetre} scale={scale} onScale={onScale} />
        <SyncedControls
          target={target}
          bearing={bearing}
          onBearing={onBearing}
          unitsPerMetre={unitsPerMetre}
          onScale={onScale}
        />
        <ambientLight intensity={LIGHT_AMBIENT} />
        <directionalLight position={SUN_POSITION} intensity={LIGHT_SUN} />
        <gridHelper args={[SCENE_SIZE * GRID_SIZE_SHARE, GRID_DIVISIONS, COLOR_GRID, COLOR_GRID]} />
        <LiveLines lines={lines} upTo={upTo} here={here} />
        {here && (
          <mesh position={here} rotation={rotation}>
            <boxGeometry args={PCB_SIZE} />
            <meshStandardMaterial color={COLOR_PCB} />
          </mesh>
        )}
      </Canvas>
      {track.points.length === 0 && <div className="overlay">No GPS fixes in this run</div>}
      <label className="scene-control">
        Height ×
        <select value={heightScale} onChange={(e) => setHeightScale(Number(e.target.value))}>
          {HEIGHT_SCALES.map((s) => (
            <option key={s} value={s}>
              {s}
            </option>
          ))}
        </select>
      </label>
    </div>
  );
}

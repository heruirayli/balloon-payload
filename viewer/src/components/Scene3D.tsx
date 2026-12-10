import { useEffect, useMemo, useState } from "react";
import { Canvas, useThree } from "@react-three/fiber";
import { Line, OrbitControls } from "@react-three/drei";
import { Euler, OrthographicCamera } from "three";
import {
  CAMERA_DEPTH,
  CAMERA_HEIGHT_SHARE,
  LINE_BOLD_PX,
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
  MIN_TRACK_EXTENT_M,
  LIGHT_SUN,
  PCB_SIZE,
  SCENE_FIT_MARGIN,
  SCENE_SIZE,
  SUN_POSITION,
} from "../constants";
import { indexAt, pointAt } from "../data/track";
import type { Sample, Track, TrackPoint } from "../data/types";

type Vec3 = [number, number, number];

interface Props {
  track: Track;
  time: number;
  sample: Sample | null;
}

// Zooms the orthographic camera so the scene fits the panel
function FitCamera({ height }: { height: number }) {
  const { camera, size } = useThree();
  useEffect(() => {
    const ortho = camera as OrthographicCamera;
    ortho.zoom = Math.min(size.width, size.height) / (SCENE_SIZE * SCENE_FIT_MARGIN);
    ortho.lookAt(0, height / 2, 0);
    ortho.updateProjectionMatrix();
  }, [camera, size, height]);
  return null;
}

// Largest height exaggeration that keeps the climb no taller than the drift is wide
function autoHeightScale(track: Track): number {
  const fitting = HEIGHT_SCALES.filter((s) => track.maxHeight_m * s <= track.horizontalExtent_m);
  return fitting.length > 0 ? fitting[fitting.length - 1] : HEIGHT_SCALES[0];
}

// The travelled path in a 2.5D view: height above the start, drift east and north
export function Scene3D({ track, time, sample }: Props) {
  const [heightScale, setHeightScale] = useState(() => autoHeightScale(track));
  useEffect(() => setHeightScale(autoHeightScale(track)), [track]);

  const extent = Math.max(track.horizontalExtent_m, track.maxHeight_m * heightScale, MIN_TRACK_EXTENT_M);
  const scale = SCENE_SIZE / extent;

  // Scene position of a track point, east is x, up is y, north is -z
  const toScene = (p: TrackPoint, onGround = false): Vec3 => [
    (p.east_m - track.center_m.east) * scale,
    onGround ? 0 : p.height_m * heightScale * scale,
    -(p.north_m - track.center_m.north) * scale,
  ];

  const path = useMemo(() => track.points.map((p) => toScene(p)), [track, scale, heightScale]);
  const shadow = useMemo(() => track.points.map((p) => toScene(p, true)), [track, scale]);
  const top = useMemo(() => Math.max(0, ...path.map((p) => p[1])), [path]);

  const current = pointAt(track.points, time);
  const upTo = indexAt(track.points, time);
  const travelled = current ? [...path.slice(0, upTo + 1), toScene(current)] : [];
  const here = current ? toScene(current) : null;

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
        camera={{
          position: [SCENE_SIZE, SCENE_SIZE * CAMERA_HEIGHT_SHARE, SCENE_SIZE],
          near: -CAMERA_DEPTH,
          far: CAMERA_DEPTH,
        }}
        className="fill"
      >
        <FitCamera height={top} />
        <OrbitControls target={[0, top / 2, 0]} enableDamping={false} />
        <ambientLight intensity={LIGHT_AMBIENT} />
        <directionalLight position={SUN_POSITION} intensity={LIGHT_SUN} />
        <gridHelper args={[SCENE_SIZE * GRID_SIZE_SHARE, GRID_DIVISIONS, COLOR_GRID, COLOR_GRID]} />

        {/* Whole path, its shadow on the ground, and the part travelled so far */}
        {path.length > 1 && <Line points={path} color={COLOR_TRACK} lineWidth={1} />}
        {shadow.length > 1 && <Line points={shadow} color={COLOR_SHADOW} lineWidth={1} />}
        {travelled.length > 1 && <Line points={travelled} color={COLOR_ACCENT} lineWidth={LINE_BOLD_PX} />}

        {/* The PCB, with a line down to the ground below it */}
        {here && (
          <>
            <Line points={[here, [here[0], 0, here[2]]]} color={COLOR_TRACK} lineWidth={1} dashed />
            <mesh position={here} rotation={rotation}>
              <boxGeometry args={PCB_SIZE} />
              <meshStandardMaterial color={COLOR_PCB} />
            </mesh>
          </>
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

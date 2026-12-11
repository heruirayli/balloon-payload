import { Suspense, lazy, useCallback, useEffect, useMemo, useRef, useState } from "react";
import { DEFAULT_SPEED, MS_PER_S, PLAYBACK_FRAME_MS } from "./constants";
import { normalizeBearing } from "./sync";
import { defaultSession, parseCsv } from "./data/parse";
import { altitudeSeries, ascentRate, buildTrack, cleanSession, indexAt, pointAt } from "./data/track";
import { makeDemoCsv } from "./data/demo";
import type { Session } from "./data/types";
import { formatDuration } from "./format";
import { Profile } from "./components/Profile";
import { Playback } from "./components/Playback";
import { Readout } from "./components/Readout";
import { LoadGuard } from "./components/LoadGuard";

// The map and 3D libraries are large, so they load only once a file is opened
const MapView = lazy(() => import("./components/MapView").then((m) => ({ default: m.MapView })));
const Scene3D = lazy(() => import("./components/Scene3D").then((m) => ({ default: m.Scene3D })));

const DEMO_NAME = "Simulated flight (not real data)";

export default function App() {
  const [sessions, setSessions] = useState<Session[]>([]);
  const [selected, setSelected] = useState(0);
  const [source, setSource] = useState("");
  const [error, setError] = useState("");
  const [time, setTimeState] = useState(0);
  const [playing, setPlaying] = useState(false);
  const [speed, setSpeed] = useState(DEFAULT_SPEED);
  const [bearing, setBearingState] = useState(0); // Shared by the map and the 2.5D view
  const [scale, setScaleState] = useState<number | null>(null); // Shared metres per pixel, null until both views fit
  const [dragging, setDragging] = useState(false);
  const dragDepth = useRef(0); // Elements the dragged file is over, the page keeps its outline until 0
  const timeRef = useRef(0); // Exact playback time, the screen catches up about 30 times a second

  const raw = sessions[selected] ?? null;
  const damaged = raw ? raw.skippedRows : 0;
  const damagedNote = damaged > 0 ? " · " + damaged + (damaged === 1 ? " damaged row" : " damaged rows") + " left out" : "";
  const session = useMemo(() => (raw ? cleanSession(raw) : null), [raw]);
  const track = useMemo(() => (session ? buildTrack(session) : null), [session]);
  const series = useMemo(() => (session && track ? altitudeSeries(session, track.heightSource) : []), [session, track]);
  const duration = session ? session.samples[session.samples.length - 1].t : 0;

  const setTime = useCallback((t: number) => {
    timeRef.current = t;
    setTimeState(t);
  }, []);
  const setBearing = useCallback((b: number) => setBearingState(normalizeBearing(b)), []);

  // Zoom shared by both views. When a run opens, each view says how far out it needs to be
  // to show the whole path, and both use the further one
  const setScale = useCallback((mpp: number, fitting: boolean) => {
    setScaleState((current) => (fitting && current !== null ? Math.max(current, mpp) : mpp));
  }, []);

  // Advance the playback time, redrawing at most about 30 times a second
  useEffect(() => {
    if (!playing) {
      return;
    }
    let frame = 0;
    let last = performance.now();
    let lastDrawn = last;
    const step = (now: number) => {
      timeRef.current = Math.min(duration, timeRef.current + ((now - last) / MS_PER_S) * speed);
      last = now;
      if (now - lastDrawn >= PLAYBACK_FRAME_MS || timeRef.current >= duration) {
        lastDrawn = now;
        setTimeState(timeRef.current);
      }
      if (timeRef.current >= duration) {
        setPlaying(false);
        return;
      }
      frame = requestAnimationFrame(step);
    };
    frame = requestAnimationFrame(step);
    return () => cancelAnimationFrame(frame);
  }, [playing, speed, duration]);

  const toggle = () => {
    if (!playing && timeRef.current >= duration) {
      setTime(0);
    }
    setPlaying((p) => !p);
  };

  // Space bar plays and pauses
  useEffect(() => {
    const onKey = (e: KeyboardEvent) => {
      // The timeline slider doesn't use Space, so it still plays and pauses after scrubbing
      const typing =
        (e.target instanceof HTMLInputElement && e.target.type !== "range") || e.target instanceof HTMLSelectElement;
      if (e.code === "Space" && session && !typing) {
        e.preventDefault();
        toggle();
      }
    };
    window.addEventListener("keydown", onKey);
    return () => window.removeEventListener("keydown", onKey);
  });

  // Read a CSV and show its best run
  const load = (text: string, name: string) => {
    const found = parseCsv(text);
    if (found.length === 0) {
      setError(name + " has no flight.csv or bench.csv rows");
      return;
    }
    setError("");
    setSessions(found);
    setSelected(defaultSession(found));
    setSource(name);
    setTime(0);
    setPlaying(false);
    setScaleState(null);
  };

  const openFile = (file: File | undefined) => {
    if (file) {
      file.text().then((text) => load(text, file.name));
    }
  };

  const pickRun = (index: number) => {
    setSelected(index);
    setTime(0);
    setPlaying(false);
    setScaleState(null);
  };

  // Values at the playback time
  const sampleIndex = session ? indexAt(session.samples, time) : -1;
  const sample = session && sampleIndex >= 0 ? session.samples[sampleIndex] : null;
  const firstFix_s = track && track.points.length > 0 ? track.points[0].t : null;
  const position = track && firstFix_s !== null && time >= firstFix_s ? pointAt(track.points, time) : null; // None before the first fix
  const rate = ascentRate(series, time);
  const altitudeIndex = indexAt(series, time);
  const altitude = altitudeIndex >= 0 ? series[altitudeIndex].h : null;
  const height = altitude !== null ? altitude - series[0].h : null; // Above the first reading, works without GPS

  return (
    <div
      className={"app" + (dragging ? " dragging" : "")}
      onDragEnter={() => {
        dragDepth.current++;
        setDragging(true);
      }}
      onDragOver={(e) => e.preventDefault()}
      onDragLeave={() => {
        // Moving onto a child element also fires dragleave, so only clear the outline
        // once the file has left the whole page
        dragDepth.current--;
        if (dragDepth.current <= 0) {
          dragDepth.current = 0;
          setDragging(false);
        }
      }}
      onDrop={(e) => {
        e.preventDefault();
        dragDepth.current = 0;
        setDragging(false);
        openFile(e.dataTransfer.files[0]);
      }}
    >
      <header>
        <div className="title">
          <strong>Payload Tracer</strong>
          {source && (
            <span className="muted" title={source + damagedNote}>
              {source + damagedNote}
            </span>
          )}
          {sessions.length > 1 && (
            <select value={selected} onChange={(e) => pickRun(Number(e.target.value))} aria-label="Run">
              {sessions.map((s, i) => (
                <option key={i} value={i}>
                  Run {i + 1} ({formatDuration(s.samples[s.samples.length - 1].t)})
                </option>
              ))}
            </select>
          )}
        </div>
        <div className="actions">
          <label className="button">
            Open CSV
            <input
              type="file"
              accept=".csv,text/csv"
              hidden
              onChange={(e) => {
                openFile(e.target.files?.[0]);
                e.target.value = ""; // So picking the same file again still opens it
              }}
            />
          </label>
          <button onClick={() => load(makeDemoCsv(), DEMO_NAME)}>Simulated flight</button>
        </div>
      </header>

      {error && <div className="error">{error}</div>}

      {!session || !track ? (
        <div className="empty">
          <p>
            Open <code>flight.csv</code> or <code>bench.csv</code> from <code>sd-export/</code>, made by{" "}
            <code>scripts/read-sd.ps1</code>. You can also drop a file here, or try the simulated flight.
          </p>
        </div>
      ) : (
        <main>
          <section className="map">
            <LoadGuard>
              <Suspense fallback={null}>
                <MapView
                  track={track}
                  time={time}
                  bearing={bearing}
                  onBearing={setBearing}
                  scale={scale}
                  onScale={setScale}
                />
              </Suspense>
            </LoadGuard>
          </section>
          <section className="scene">
            <LoadGuard>
              <Suspense fallback={null}>
                <Scene3D
                  track={track}
                  time={time}
                  sample={sample}
                  bearing={bearing}
                  onBearing={setBearing}
                  scale={scale}
                  onScale={setScale}
                />
              </Suspense>
            </LoadGuard>
          </section>
          <aside>
            <Readout time={time} sample={sample} position={position} altitude={altitude} height={height} rate={rate} />
          </aside>
          <section className="timeline">
            <Profile series={series} duration={duration} time={time} onSeek={setTime} />
            <Playback
              playing={playing}
              time={time}
              duration={duration}
              speed={speed}
              onToggle={toggle}
              onSeek={setTime}
              onSpeed={setSpeed}
            />
          </section>
        </main>
      )}
    </div>
  );
}

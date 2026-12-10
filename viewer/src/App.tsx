import { useEffect, useMemo, useState } from "react";
import { DEFAULT_SPEED, MS_PER_S } from "./constants";
import { defaultSession, parseCsv } from "./data/parse";
import { altitudeSeries, ascentRate, buildTrack, cleanSession, indexAt, pointAt } from "./data/track";
import { makeDemoCsv } from "./data/demo";
import type { Session } from "./data/types";
import { formatDuration } from "./format";
import { MapView } from "./components/MapView";
import { Scene3D } from "./components/Scene3D";
import { Profile } from "./components/Profile";
import { Playback } from "./components/Playback";
import { Readout } from "./components/Readout";

const DEMO_NAME = "Simulated flight (made up, not real data)";

export default function App() {
  const [sessions, setSessions] = useState<Session[]>([]);
  const [selected, setSelected] = useState(0);
  const [source, setSource] = useState("");
  const [error, setError] = useState("");
  const [time, setTime] = useState(0);
  const [playing, setPlaying] = useState(false);
  const [speed, setSpeed] = useState(DEFAULT_SPEED);
  const [dragging, setDragging] = useState(false);

  const raw = sessions[selected] ?? null;
  const session = useMemo(() => (raw ? cleanSession(raw) : null), [raw]);
  const track = useMemo(() => (session ? buildTrack(session) : null), [session]);
  const series = useMemo(() => (session && track ? altitudeSeries(session, track.heightSource) : []), [session, track]);
  const duration = session ? session.samples[session.samples.length - 1].t : 0;

  // Advance the playback time every frame while playing
  useEffect(() => {
    if (!playing) {
      return;
    }
    let frame = 0;
    let last = performance.now();
    const step = (now: number) => {
      const elapsed = ((now - last) / MS_PER_S) * speed;
      last = now;
      setTime((t) => Math.min(duration, t + elapsed));
      frame = requestAnimationFrame(step);
    };
    frame = requestAnimationFrame(step);
    return () => cancelAnimationFrame(frame);
  }, [playing, speed, duration]);

  // Stop at the end of the run
  useEffect(() => {
    if (playing && time >= duration) {
      setPlaying(false);
    }
  }, [playing, time, duration]);

  const toggle = () => {
    if (!playing && time >= duration) {
      setTime(0);
    }
    setPlaying((p) => !p);
  };

  // Space bar plays and pauses
  useEffect(() => {
    const onKey = (e: KeyboardEvent) => {
      const typing = e.target instanceof HTMLInputElement || e.target instanceof HTMLSelectElement;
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
  };

  // Values at the playback time
  const sampleIndex = session ? indexAt(session.samples, time) : -1;
  const sample = session && sampleIndex >= 0 ? session.samples[sampleIndex] : null;
  const position = track ? pointAt(track.points, time) : null;
  const rate = ascentRate(series, time);
  const altitudeIndex = indexAt(series, time);
  const altitude = altitudeIndex >= 0 ? series[altitudeIndex].h : null;

  return (
    <div
      className={"app" + (dragging ? " dragging" : "")}
      onDragOver={(e) => {
        e.preventDefault();
        setDragging(true);
      }}
      onDragLeave={() => setDragging(false)}
      onDrop={(e) => {
        e.preventDefault();
        setDragging(false);
        openFile(e.dataTransfer.files[0]);
      }}
    >
      <header>
        <strong>Payload Viewer</strong>
        {source && <span className="muted">{source}</span>}
        {sessions.length > 1 && (
          <select value={selected} onChange={(e) => pickRun(Number(e.target.value))} aria-label="Run">
            {sessions.map((s, i) => (
              <option key={i} value={i}>
                Run {i + 1} ({formatDuration(s.samples[s.samples.length - 1].t)})
              </option>
            ))}
          </select>
        )}
        <span className="spacer" />
        <label className="button">
          Open CSV
          <input type="file" accept=".csv,text/csv" hidden onChange={(e) => openFile(e.target.files?.[0])} />
        </label>
        <button onClick={() => load(makeDemoCsv(), DEMO_NAME)}>Simulated flight</button>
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
            <MapView track={track} time={time} />
          </section>
          <section className="scene">
            <Scene3D track={track} time={time} sample={sample} />
          </section>
          <aside>
            <Readout time={time} sample={sample} position={position} altitude={altitude} rate={rate} />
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

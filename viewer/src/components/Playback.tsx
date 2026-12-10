import { PLAYBACK_SPEEDS } from "../constants";
import { formatDuration } from "../format";

interface Props {
  playing: boolean;
  time: number;
  duration: number;
  speed: number;
  onToggle: () => void;
  onSeek: (time: number) => void;
  onSpeed: (speed: number) => void;
}

const SLIDER_STEP_S = 1;

// Play, pause, scrub and speed controls
export function Playback({ playing, time, duration, speed, onToggle, onSeek, onSpeed }: Props) {
  return (
    <div className="playback">
      <button onClick={onToggle} aria-label={playing ? "Pause" : "Play"}>
        {playing ? "Pause" : "Play"}
      </button>
      <input
        type="range"
        min={0}
        max={duration}
        step={SLIDER_STEP_S}
        value={time}
        onChange={(e) => onSeek(Number(e.target.value))}
        aria-label="Playback position"
      />
      <span className="time">
        {formatDuration(time)} / {formatDuration(duration)}
      </span>
      <select value={speed} onChange={(e) => onSpeed(Number(e.target.value))} aria-label="Playback speed">
        {PLAYBACK_SPEEDS.map((s) => (
          <option key={s} value={s}>
            {s}×
          </option>
        ))}
      </select>
    </div>
  );
}

import { useMemo, useRef } from "react";
import { PROFILE_HEIGHT, PROFILE_PADDING, PROFILE_WIDTH, DECIMALS_NONE } from "../constants";
import { formatValue } from "../format";

interface Props {
  series: { t: number; h: number }[];
  duration: number;
  time: number;
  onSeek: (time: number) => void;
}

const LEFT_BUTTON = 1;

// Altitude over the whole run, with the playback position. Click or drag to seek
export function Profile({ series, duration, time, onSeek }: Props) {
  const svg = useRef<SVGSVGElement>(null);

  const chart = useMemo(() => {
    if (series.length < 2 || duration <= 0) {
      return null;
    }
    const heights = series.map((p) => p.h);
    const low = Math.min(...heights);
    const high = Math.max(...heights);
    const range = high - low || 1;
    const x = (t: number) => (t / duration) * PROFILE_WIDTH;
    const usable = PROFILE_HEIGHT - PROFILE_PADDING - PROFILE_PADDING;
    const y = (h: number) => PROFILE_HEIGHT - PROFILE_PADDING - ((h - low) / range) * usable;
    const path = series.map((p, i) => (i === 0 ? "M" : "L") + x(p.t).toFixed(1) + "," + y(p.h).toFixed(1)).join("");
    const top = series[heights.indexOf(high)];
    return { path, low, high, topX: x(top.t), topY: y(top.h) };
  }, [series, duration]);

  // Turn a pointer position into a playback time
  const seek = (clientX: number) => {
    const rect = svg.current?.getBoundingClientRect();
    if (!rect || duration <= 0) {
      return;
    }
    const share = Math.min(1, Math.max(0, (clientX - rect.left) / rect.width));
    onSeek(share * duration);
  };

  if (!chart) {
    return <div className="profile empty">No altitude data in this run</div>;
  }
  const playX = duration > 0 ? (time / duration) * PROFILE_WIDTH : 0;
  return (
    <div className="profile">
      <span className="profile-label">
        {formatValue(chart.high, DECIMALS_NONE, "m")} max, {formatValue(chart.low, DECIMALS_NONE, "m")} min
      </span>
      <svg
        ref={svg}
        viewBox={`0 0 ${PROFILE_WIDTH} ${PROFILE_HEIGHT}`}
        preserveAspectRatio="none"
        onPointerDown={(e) => seek(e.clientX)}
        onPointerMove={(e) => {
          if (e.buttons === LEFT_BUTTON) {
            seek(e.clientX);
          }
        }}
      >
        <path d={chart.path} className="profile-line" vectorEffect="non-scaling-stroke" />
        <line x1={chart.topX} x2={chart.topX} y1={chart.topY} y2={PROFILE_HEIGHT} className="profile-top" vectorEffect="non-scaling-stroke" />
        <line x1={playX} x2={playX} y1={0} y2={PROFILE_HEIGHT} className="profile-head" vectorEffect="non-scaling-stroke" />
      </svg>
    </div>
  );
}

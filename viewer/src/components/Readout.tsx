import { DECIMALS_COORD, DECIMALS_NONE, DECIMALS_ONE, DECIMALS_TWO } from "../constants";
import { formatDuration, formatValue } from "../format";
import type { Sample, TrackPoint } from "../data/types";

interface Props {
  time: number;
  sample: Sample | null;
  position: TrackPoint | null;
  altitude: number | null;
  rate: number | null;
}

// Flight measurements at the playback time
export function Readout({ time, sample, position, altitude, rate }: Props) {
  const items: [string, string][] = [
    ["Flight time", formatDuration(time)],
    ["Altitude", formatValue(altitude, DECIMALS_NONE, "m")],
    ["Height above launch", formatValue(position?.height_m, DECIMALS_NONE, "m")],
    ["Vertical speed", formatValue(rate, DECIMALS_ONE, "m/s")],
    ["Pressure", formatValue(sample?.pressure_kPa, DECIMALS_TWO, "kPa")],
    ["Temperature", formatValue(sample?.temp_degC, DECIMALS_ONE, "°C")],
    ["Position", position ? position.lat.toFixed(DECIMALS_COORD) + ", " + position.lon.toFixed(DECIMALS_COORD) : "—"],
    ["Heading", formatValue(sample?.heading_deg, DECIMALS_NONE, "°")],
    ["Roll / pitch", formatValue(sample?.roll_deg, DECIMALS_NONE, "°") + " / " + formatValue(sample?.pitch_deg, DECIMALS_NONE, "°")],
  ];

  return (
    <dl className="readout">
      {items.map(([label, value]) => (
        <div key={label}>
          <dt>{label}</dt>
          <dd>{value}</dd>
        </div>
      ))}
    </dl>
  );
}

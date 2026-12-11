import { memo } from "react";
import { DECIMALS_COORD, DECIMALS_NONE, DECIMALS_ONE, DECIMALS_TWO } from "../constants";
import { formatDuration, formatValue } from "../format";
import type { Sample, TrackPoint } from "../data/types";

interface Props {
  time: number;
  sample: Sample | null;
  position: TrackPoint | null;
  altitude: number | null;
  height: number | null; // Above the start of the run
  rate: number | null;
}

// Flight measurements at the playback time, in sections that fold away
export const Readout = memo(function Readout({ time, sample, position, altitude, height, rate }: Props) {
  const sections: [string, [string, string][]][] = [
    [
      "Flight",
      [
        ["Flight time", formatDuration(time)],
        ["Altitude", formatValue(altitude, DECIMALS_NONE, "m")],
        ["Height above launch", formatValue(height, DECIMALS_NONE, "m")],
        ["Vertical speed", formatValue(rate, DECIMALS_ONE, "m/s")],
      ],
    ],
    [
      "Atmosphere",
      [
        ["Pressure", formatValue(sample?.pressure_kPa, DECIMALS_TWO, "kPa")],
        ["Temperature", formatValue(sample?.temp_degC, DECIMALS_ONE, "°C")],
      ],
    ],
    [
      "Position",
      [
        ["Latitude", formatValue(position?.lat, DECIMALS_COORD, "°")],
        ["Longitude", formatValue(position?.lon, DECIMALS_COORD, "°")],
      ],
    ],
    [
      "Orientation",
      [
        ["Heading", formatValue(sample?.heading_deg, DECIMALS_NONE, "°")],
        ["Roll", formatValue(sample?.roll_deg, DECIMALS_NONE, "°")],
        ["Pitch", formatValue(sample?.pitch_deg, DECIMALS_NONE, "°")],
      ],
    ],
  ];

  return (
    <div className="readout">
      {sections.map(([title, items]) => (
        <details key={title} open>
          <summary>{title}</summary>
          <dl>
            {items.map(([label, value]) => (
              <div key={label}>
                <dt>{label}</dt>
                <dd>{value}</dd>
              </div>
            ))}
          </dl>
        </details>
      ))}
    </div>
  );
});

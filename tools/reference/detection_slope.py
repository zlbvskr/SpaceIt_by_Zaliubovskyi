# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (c) 2026 Roman Zaliubovskyi

"""Generate an independent analytic oracle for the Phase 1 detection edges."""

import argparse
import csv
import io
import math
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
GOLDEN = ROOT / "docs/validation/ui-v3-phase1/detection-slope-golden.csv"
SAMPLE_RATES = (44100, 48000, 96000, 192000)
CUTOFFS = (20, 1000, 20000)
SLOPES = (12, 24, 48)
DEFAULT_SLOPE = 24
WARPED_RATIOS = (0.2, 0.32, 0.5, 0.7, 0.87, 1.0, 1.15, 1.45, 2.0, 4.0)


def magnitude_db(rate: float, cutoff: float, frequency: float, slope: int, high_pass: bool) -> float:
    """Apply the bilinear substitution to the analog Butterworth magnitude."""
    warped_frequency = math.tan(math.pi * frequency / rate)
    warped_cutoff = math.tan(math.pi * cutoff / rate)
    ratio = warped_cutoff / warped_frequency if high_pass else warped_frequency / warped_cutoff
    order = slope // 6
    return -10.0 / math.log(10.0) * math.log1p(ratio ** (2 * order))


def render_csv() -> str:
    out = io.StringIO(newline="")
    writer = csv.writer(out, lineterminator="\n")
    writer.writerow(("edge", "sample_rate_hz", "slope_db_oct", "cutoff_hz", "probe_hz", "gain_db"))
    for edge in ("hp", "lp"):
        for rate in SAMPLE_RATES:
            for slope in SLOPES:
                for cutoff in CUTOFFS:
                    cutoff = min(cutoff, 0.46 * rate)
                    warped_cutoff = math.tan(math.pi * cutoff / rate)
                    for ratio in WARPED_RATIOS:
                        probe = format(rate / math.pi * math.atan(warped_cutoff * ratio), ".14g")
                        gain = magnitude_db(rate, cutoff, float(probe), slope, edge == "hp")
                        writer.writerow((edge, rate, slope, format(cutoff, ".14g"), probe, format(gain, ".14g")))
    return out.getvalue()


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=GOLDEN)
    parser.add_argument("--check", action="store_true", help="compare to the archived CSV without writing")
    args = parser.parse_args()
    expected = render_csv().encode("ascii")
    if args.check:
        if args.output.read_bytes() != expected:
            parser.exit(1, f"Detection slope golden differs: {args.output}\n")
        print(f"Verified {expected.count(bytes([10])) - 1} analytic rows.")
        return
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(expected)


if __name__ == "__main__":
    main()

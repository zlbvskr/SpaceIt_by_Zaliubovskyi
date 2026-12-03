# SpaceIt controls and session state

## Host parameters

The host registers these parameters in the order shown. All use version hint 1.

| Editor control | Host parameter ID | Range or choices | Default |
| --- | --- | --- | --- |
| SPACE | `space` | 0–100%, in 0.1-point steps | 25% |
| DETECT | `keySource` | External, Self | External |
| LOW CUT | `rangeLowHz` | 20–20,000 Hz, logarithmic | 20 Hz |
| HIGH CUT | `rangeHighHz` | 20–20,000 Hz, logarithmic | 20,000 Hz |
| ATTACK | `attackMs` | 0.5–60 ms | 4 ms |
| RELEASE | `releaseMs` | 20–600 ms | 95 ms |
| SENSITIVITY | `sensitivityDb` | −72 to −12 dBFS | −45 dBFS |
| MAX CUT | `maxCutDb` | 1–18 dB | 12 dB |
| BYPASS | `bypass` | Off, On | Off |
| STEREO | `stereoMode` | L/R, M/S | L/R |
| FOCUS | `focus` | −100 to +100 | 0 |
| LOW CUT slope | `LOWCUT_SLOPE` | 12, 24, 48 dB/oct | 24 dB/oct |
| HIGH CUT slope | `HIGHCUT_SLOPE` | 12, 24, 48 dB/oct | 24 dB/oct |

## Key and attenuation

- **DETECT** selects the auxiliary input in External mode or the dry program in Self mode. With External selected and an unavailable key bus, the plug-in stays in External mode. Lower **SENSITIVITY** to let quieter bands trigger the cut.
- **LOW CUT** and **HIGH CUT** set the detector range. Their Butterworth slopes shape the detector input, with a short taper across the affected bands. The outer endpoints open their respective edges. The controls keep the edges at least one sixteenth of an octave apart. LISTEN KEY applies its own preview filter.
- **SPACE** scales requested band depth. After transitions settle, 0% passes the normal output through dry. **MAX CUT** sets the maximum target per band before the neighboring filters combine.
- **ATTACK** controls the maximum rise rate. **RELEASE** controls the time constant for reductions to fade. Falling targets have a 3 ms hold. **BYPASS** fades to dry over 10 ms when switched in the editor, and host-forced bypass returns dry immediately.
- **STEREO** selects the attenuation domain. With FOCUS centered, stereo processing is linked and either choice gives the same result. With off-center FOCUS, L/R weights the left and right cuts, and M/S weights the mid and side cuts. Positive FOCUS protects Left or Mid, and negative FOCUS protects Right or Side. Mono uses the linked path.

## Editor actions

| Control | Behavior |
| --- | --- |
| FREEZE | Arms a capture and holds the key's band shape once there is enough key activity. SPACE, MAX CUT, FOCUS and timing still apply. |
| DELTA | Auditions the difference between the dry and normally processed signals. |
| LISTEN KEY | Auditions the selected key through its preview filters. |
| UI SCALE | Requests a new editor size. |
| RENDERER | Selects an available rendering backend for the editor window. |
| REDUCE MOTION | Reduces display history and disables decorative transitions. |

Host state saves the parameter values and a captured Freeze shape. Opening a saved state restores normal monitoring. Pending Freeze and the SET drawer are transient. DELTA and LISTEN KEY are exclusive, and closing the editor returns to normal monitoring.

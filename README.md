# SpaceIt by Zaliubovskyi: open-source spectral sidechain EQ plugin

SpaceIt uses a key signal to drive a dynamic equalizer on the track where you insert it.

![SpaceIt with the main and key spectrum displays](docs/images/overview.png)

*Main view with demo data.*

## What it does

SpaceIt listens to a sidechain send or to the dry input of the track it processes. When the key crosses the detector threshold, SpaceIt applies frequency-selective attenuation to the program signal. Adjust the key range and timing to control where and when the cut happens. The main and key displays show the input activity and the resulting cut.

- Mono or stereo program audio with one optional mono or stereo sidechain.
- Linked detection with L/R or M/S attenuation and an adjustable FOCUS control.
- Freeze a detected shape, hear the removed signal, or audition the key.
- Zero added samples of plug-in latency.

## Screenshots

![SpaceIt faceplate with numbered controls](docs/images/controls.png)

*Front-panel controls with demo data.*

![SET drawer with Advanced and App controls](docs/images/drawer.png)

*Open SET drawer with demo data.*

![SpaceIt monitors and switches in Bypass, Freeze and Delta](docs/images/states.png)

*BYPASS, FREEZE and DELTA with demo data.*

## Install

No prebuilt binaries yet: build from source.

The Windows build produces VST3 and Standalone formats. The macOS preset targets VST3, AU and Standalone. The Linux preset targets VST3 and Standalone. Copy the entire `SpaceIt by Zaliubovskyi.vst3` bundle into the appropriate folder, then rescan plug-ins in your DAW.

| Platform | VST3 folder |
| --- | --- |
| Windows | `C:\Program Files\Common Files\VST3` |
| macOS | `/Library/Audio/Plug-Ins/VST3` |
| Linux | `~/.vst3` |

Use a plug-in host for an external sidechain send. The Standalone application can use Self detection.

## Quick start

1. Insert SpaceIt on the track to carve. Send the priority track to SpaceIt's auxiliary sidechain input. Consult your DAW manual for sidechain routing.
2. Open SET and set DETECT to External. Raise SPACE until the cut makes room for the key.
3. Set LOW CUT and HIGH CUT around the useful part of the key. Adjust ATTACK for the onset and RELEASE for how quickly the cut relaxes.

For **kick and bass**, put SpaceIt on the bass and send the kick to the key. Start with quick ATTACK and bring HIGH CUT toward the kick's fundamental range if its higher frequencies trigger too much cut.

For **vocal and instruments**, put SpaceIt on the instrumental group and send the vocal to the key. Use LOW CUT to reduce low-frequency triggering, then raise SPACE until the vocal sits clearly. Lengthen RELEASE if cuts between syllables sound abrupt.

## Controls

| # | Control | What it does | Notes |
| --- | --- | --- | --- |
| 1 | SPACE | Scales the amount of attenuation. | 0–100%. The default is 25%. |
| 2 | LOW CUT | Sets the lower key edge. | Fully open at 20 Hz. |
| 3 | HIGH CUT | Sets the upper key edge. | Fully open at 20 kHz. |
| 4 | ATTACK | Sets the rise time for a full-depth cut. | Smaller changes can arrive sooner. |
| 5 | RELEASE | Sets the time constant for the cut to relax. | The falling cut has a 3 ms hold. |
| 6 | LOW CUT slope | Sets the detector high-pass slope. | 12, 24 or 48 dB/oct. |
| 7 | HIGH CUT slope | Sets the detector low-pass slope. | 12, 24 or 48 dB/oct. |
| 8 | BYPASS | Fades to the dry program signal. | Bypass takes priority over audition. |
| 9 | STEREO | Chooses the L/R or M/S attenuation basis. | Centered FOCUS applies the same linked cut in either mode. |
| 10 | FREEZE | Captures the active key's band shape. | Arms a capture when the key is quiet. |
| 11 | DELTA | Auditions dry minus the normal processed signal. | Exclusive with LISTEN KEY. |
| 12 | LISTEN KEY | Auditions the selected key through its preview filters. | Exclusive with DELTA. |
| 13 | SET | Opens ADVANCED, APP, GUIDE and license information. | Esc closes the drawer. |
|  | ADVANCED | Holds DETECT, FOCUS, SENSITIVITY and MAX CUT. | FOCUS reduces the cut in one stereo domain. |
|  | APP | Holds UI SCALE, RENDERER and REDUCE MOTION. | Available renderer choices depend on the editor's host window. |

Drag a dial, hold Shift for fine control, or double-click to reset it. Dials also respond to the mouse wheel and keyboard. Use Tab to focus controls and hover to show tooltips. Drag the HP and LP handles on the KEY display to adjust the same edges as the dials.

See [Parameters](docs/PARAMETERS.md) for host IDs, ranges, defaults and state behavior.

## Reading the monitors

**KEY** shows the selected key spectrum in dBFS. The HP and LP markers show the key range. **MAIN** shows the program spectrum, the pre-cut ghost and the cut curtain. The peak readout gives the strongest displayed attenuation and its frequency. Lamps reflect the corresponding switches. Captions such as NO KEY, FROZEN and DELTA show detector or monitoring state.

## Troubleshooting

- **No cut.** Check the sidechain send, confirm DETECT is External, raise SPACE and check SENSITIVITY.
- **NO KEY.** Check that the host enables the auxiliary input and that the send carries signal in the selected frequency range.
- **Cut sounds uneven between notes.** Widen the key range or lengthen RELEASE, then compare the dry signal using BYPASS.
- **Output sounds thin or isolated.** Check whether DELTA or LISTEN KEY is active and switch back to normal monitoring.

## How it works

A 32-band IIR detector measures smoothed key power and applies a threshold and a frequency-range weight. That activity drives a linked bank of time-domain cut filters. Attack, hold and release smooth the changes, and a fixed overlap fit accounts for neighboring filters. Processing uses no lookahead and reports zero added samples.

## Build from source

Use CMake 3.22 or newer, Git, and a C++20 compiler. On Windows, the `windows-x64` preset uses Visual Studio 2026 with the C++ desktop workload. The `windows-ci` preset uses CMake's default installed generator. On macOS, use Xcode command-line tools and Ninja. On Linux, use GCC or Clang, Ninja, and the ALSA, JACK, font and X11 development packages listed in [CI](.github/workflows/ci.yml).

The first plug-in configure fetches JUCE 9.0.6 at commit `654bdbc7a9db0dae90849b44abe91f339e9f0768` and verifies the archive's SHA-256 digest. For an offline build, pass `-DSPACEIT_JUCE_DIR=<path-to-JUCE-9.0.6>` when configuring.

```sh
cmake --preset windows-x64
cmake --build --preset windows-release
ctest --preset windows-release --output-on-failure
```

Use `macos` and `macos-release` on macOS, or `linux` and `linux-release` on Linux. For headless Linux tests, run `xvfb-run -a ctest --preset linux-release --output-on-failure`. Use `-DSPACEIT_BUILD_PLUGIN=OFF` to build and test the DSP without JUCE.

The VST3 bundle appears under `build/<configure-preset>/SpaceIt_artefacts/Release/VST3/`. The other formats have their own folders alongside VST3.

## Project structure

```text
src/dsp/       Standard C++ audio engine
src/plugin/    JUCE host adapter
src/ui/        Editor, controls and monitors
ui/assets/     Embedded faceplate assets and fonts
tests/         Audio, state, parameter and editor checks
tools/reference/ Independent DSP math
```

See [Architecture](docs/ARCHITECTURE.md) for the signal and state boundaries.

## Contributing

Build the Release preset for your platform and run CTest before submitting a change. Use the checked-in clang-format rules. Preserve host parameter IDs, state compatibility and real-time callback guarantees. Include a focused test when changing audio or saved state.

## License

SpaceIt is licensed under AGPL-3.0-or-later. See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Credits

SpaceIt is by Roman Zaliubovskyi. The interface uses Cormorant Garamond Light and Pinyon Script Regular under the SIL Open Font License.

VST is a trademark of Steinberg Media Technologies GmbH, registered in Europe and other countries.

## Support

[ko-fi.com/zlbvskr](https://ko-fi.com/zlbvskr)

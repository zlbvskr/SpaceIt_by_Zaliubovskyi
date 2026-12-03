# Building and testing

```sh
cmake --preset windows-x64
cmake --build --preset windows-release
ctest --preset windows-release --output-on-failure
```

On macOS, use the `macos` configure preset and `macos-release` for build and test. On Linux, use `linux` and `linux-release`. For headless Linux tests, run `xvfb-run -a ctest --preset linux-release --output-on-failure`. Pass `-DSPACEIT_JUCE_DIR=<local-source>` to configure offline, or `-DSPACEIT_BUILD_PLUGIN=OFF` for the standalone DSP tests.

## Layering

- `src/dsp` is standard-library C++20. Its target must stay independent of JUCE.
- `src/plugin` owns JUCE host parameters, audio buses, state and the processor adapter. Keep the audio callback bounded and free of allocations, blocking, I/O and exceptions.
- `src/ui` owns rendering, timers and accessibility. Keep the editor model interface narrow and keep telemetry off the signal path.
- Test reference arithmetic must stay independent of the production DSP kernel. Preserve parameter IDs, version hints, saved state compatibility and plug-in identity.

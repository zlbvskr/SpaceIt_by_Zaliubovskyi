# Architecture

- `src/dsp` is a standard C++20 library. It owns the detector, attenuation bank, monitoring, Freeze and session-state codec.
- `src/plugin` connects JUCE audio buses, host parameters and state to the engine. The main bus is mono or stereo. The optional key bus can be mono or stereo. The plug-in neither accepts nor emits MIDI.
- `src/ui` owns the editor, rendering, interaction, accessibility and display timing. Its analysis never enters the audio signal path.
- The 32-band IIR detector smooths key power per band. Stereo detection averages power across both key channels. The range edges shape detection and taper activity across affected bands.
- A fixed overlap fit guides the cut bank. The engine applies the cut using time-domain IIR filters and reports zero added samples.
- Audio processing reads the main and optional key samples before writing output. It prepares working storage off the callback and uses fixed-capacity exchanges for editor telemetry and host state.
- State stores host parameter values and the captured Freeze shape. Audition and pending Freeze are transient. Editor close returns monitoring to normal.
- The faceplate uses compiled-in WebP assets and fonts. Each editor owns its decoded artwork and bounded engraving cache. The editor computes the display spectra separately from the detector.
- Tests use independent detector and filter reference math. Snapshot fixtures render the real editor with seeded demonstration spectra through JUCE's software renderer.

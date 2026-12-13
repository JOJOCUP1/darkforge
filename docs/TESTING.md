# DARKFORGE verification

The core tests exercise the same `Engine` and project model used by the desktop application. They are ordinary C++20 checks that remain enabled in Release builds. Offline rendering is not evidence of a working physical audio device or dropout-free live playback.

## Run the checks

From a configured source/build tree:

```powershell
cmake --build build --config Release --target darkforge_tests darkforge_cli
ctest --test-dir build -C Release --output-on-failure
```

Alternatively run `darkforge_tests.exe <results-folder>` to select where test WAVs, a project roundtrip fixture and `benchmark.json` are saved. CTest uses `test-results` under its working directory. No test uses copyrighted recordings or external services.

## Automated coverage

- Exact repeatability for fixed project/seed and identical samples across 257/512-frame callbacks; a 1-frame callback prefix is also compared. The longer render crosses arrangement section boundaries.
- Non-silent, finite, bounded audio from each of the six instruments; 44.1, 48 and 96 kHz render paths.
- Exact project text/disk roundtrips, including a filename combining Georgian and Chinese characters; malformed and truncated document rejection; preservation of the previous project after a failed parse.
- Seeded generation repeatability; complete track locks, instrument parameter locks and individual step locks during mutation; invalid numeric and structural values sanitized.
- Dynamic allocation hooks around prepared audio callbacks, tempo and scene changes, stop-to-silence and zero-frame rendering. The hooks catch C++ `new`/`new[]`, including aligned allocations, on the test thread. They do not intercept every possible operating system allocator.
- Single-note onset within one sample at fixed BPM, phase continuity through a 120-to-180 BPM change, swing delay and negative microtiming lookahead.
- WAV PCM16, PCM24 and IEEE float32 headers, frame counts, RIFF/data sizes and non-PCM `fact` count; six matching stem durations; bit-exact float export versus the playback engine; reproducible integer TPDF dither.
- Safe export replacement, pre-cancelled export preserving an existing destination, invalid sample-rate rejection and temporary-file cleanup.
- Project mailbox initial state, publishing and latest-snapshot behavior. This is not a thread-sanitizer stress test.

The benchmark runs 12,000 warmed 128-frame, six-track callbacks at 48 kHz (32 seconds of synthesized audio), records mean/p99/maximum wall time and counts calls exceeding the 2,666.667 microsecond callback deadline. It includes host scheduling interruptions. It reports measurements without making a driver or hardware reliability claim. Run Release builds with the same sample rate/buffer as the intended stage setup; repeat on the actual performance PC.

## Offline utility

```powershell
.\darkforge_cli.exe --demo .\Demo.darkforge
.\darkforge_cli.exe --demo .\Acid.darkforge Acid 303999
.\darkforge_cli.exe --render .\Demo.wav 16
.\darkforge_cli.exe --render .\MyMix.wav 32 .\MyProject.darkforge
.\darkforge_cli.exe --render .\Acid.wav 8 .\Acid.darkforge --master-only
```

`--demo <path> [style] [seed]` accepts Hypnotic, Raw, Acid, Industrial, Hard or Hybrid (case-insensitive) and an optional unsigned 32-bit seed. Supplying a style regenerates the project and enables arrangement playback. With no style, it saves the standard demo unchanged. `--render <path> [bars=16] [input-project] [--master-only]` writes a 48 kHz/24-bit master and a project snapshot, plus six stems unless the final flag is supplied. The Windows CLI reads Unicode command-line arguments directly and preserves Unicode file paths. Rendering prints the actual frame count, duration, render time, sample peak, stereo sample RMS and count of samples at/above digital full scale. RMS is not LUFS; neither true-peak nor standards-compliant loudness analysis is implemented.

Each export runs the original engine from a fresh transport start. The project's arrangement setting is retained; a disabled arrangement uses the chosen scene. Duration is `round(bars * 240 * sampleRate / BPM)` frames in 4/4 time. The endpoint is exact: reverb/delay tails are not appended and the result is not guaranteed to join without a seam. Stems retain effects and pre-fader kick-driven rumble, then receive the same nonlinear master saturation individually. Their arithmetic sum therefore differs from the saturated master. PCM output uses reproducible TPDF dither; float output is undithered. Classic RIFF files above 4 GiB are rejected with an explanation.

## Manual Windows acceptance procedure

Record Windows version, CPU, interface/driver, selected backend, sample rate, buffer size, application build and test duration with every result. These procedures must be performed on real hardware before claiming stage readiness.

1. Launch the executable, select an available WASAPI device, choose a conservative buffer, start playback and confirm both stereo channels. Repeat with an installed ASIO driver where available. Check behavior when no output device is selected.
2. Listen to every stem and the full mix on monitors and headphones. Check kick/sub interaction, acid resonance, rumble decay, sharp percussion and stereo balance. Watch levels and inspect exported waveforms for DC, discontinuities or unexpected clipping.
3. Run at least 30 minutes of six-track playback at 48 kHz/128 frames, then 96 kHz if the device supports it. Edit steps, tempo, mixer controls and energy curve during playback; launch scenes repeatedly. Record audible interruptions, CPU spikes, memory growth and device errors. Repeat under the normal stage USB/controller load.
4. Confirm an edited step, velocity, probability, note, accent/slide, microtiming and cutoff lock changes what is heard. Confirm track/note/sound locks survive generation. Verify undo/redo of edits and saves/reloads reproduce state.
5. Launch different scenes immediately before/after a bar boundary and check the intended quantization. Change BPM slowly and abruptly and check beat phase. Stop/panic from a loud passage and inspect/listen for transient discontinuities; restart from the expected beginning.
6. Save to a new path, save again, reopen and inspect recovery behavior. Try malformed/truncated files and an unwritable destination. Confirm errors are visible and the current project survives a failed load.
7. Export all formats/sample rates and stems, open them in a separate audio editor and check duration, stereo channels and level. Cancel an in-progress export; confirm its previous destination remains intact. Evaluate a loop's seam before using it as a seamless loop.
8. Resize the window, use keyboard controls, edit while playing and exercise all visible controls. Confirm no control silently advertises an unimplemented function. Record missing or confusing workflow details separately from audio faults.

VST3 hosting/scanning, external MIDI synchronization/recording, unrestricted arrangement tracks and hardware dropout testing must not be marked passed by the core test suite. They require their own implementations and tests.

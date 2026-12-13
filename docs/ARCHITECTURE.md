# DARKFORGE architecture

DARKFORGE is a standalone C++20/JUCE sequencer with six original synthesis voices. The audio engine has no JUCE dependency. Project generation, JSON persistence, device/UI code, and offline WAV export live outside the sample renderer.

## Ownership and audio handoff

The message thread owns the editable `Project`. Its fixed arrays contain six tracks, eight patterns per track, up to 64 steps per pattern, and up to 32 arrangement sections. Generation, undo snapshots, JSON parsing, file access, and UI work happen outside the audio callback.

`ProjectMailbox` is a three-slot, single-producer/single-consumer handoff. The UI copies a complete project into its private back slot, then atomically exchanges ownership of that slot. At each device callback the audio consumer acquires the newest published slot and reads it through a `const Project&`. The producer cannot overwrite the consumer's front slot. Intermediate UI publications may be superseded; the callback never copies a whole project, allocates a snapshot, or waits for a mutex. Adding another producer or retaining a read reference across the next `read()` would violate this contract.

The live `Engine` belongs exclusively to the audio side after device preparation. `prepare()` allocates effect buffers before rendering. `reset()` and `render()` use existing storage. UI meters read atomic values; scene requests and the play state are atomic. Offline export takes an immutable project snapshot and renders with a separate engine on its worker thread. Export therefore cannot advance the live transport or modify its delay state.

## Timing and scenes

The transport counts sixteenth-note positions in double precision. Each rendered sample advances by `BPM / (15 * sampleRate)`; 16 nominal steps form a four-beat bar. Pattern indexing uses the absolute nominal step modulo that track's length, so different track lengths continue their independent cycles across bars and scene changes. The step metric exposes the absolute tick, wrapping at `INT_MAX`, rather than a 16-step bar counter.

Each track has four preallocated event slots. At each nominal boundary the scheduler queues the next sixteenth, permitting negative microtiming and events whose order is changed by swing. Trigger times are evaluated for every sample, independent of callback size. The implementation copies small `Step` records into those slots; a change to an already-queued step can therefore take up to one sixteenth to become audible.

Swing delays odd nominal steps by the saved swing value, measured in fractions of a sixteenth. Microtiming adds a signed fraction of a sixteenth. Both match the project model's ranges: swing 0–0.49, microtiming −0.49–0.49. Negative timing on a bar's first step is clamped to its bar boundary, so a newly selected scene cannot sound early.

Live scene requests take effect at the next bar boundary; the requested scene is also used when starting from silence. Arrangement mode takes precedence and selects `scenes[section]`, advancing after `barsPerSection` bars and looping the configured sections. Its energy curve scales triggered velocities. Pattern phases remain continuous when scenes change. Stopping clears the transport and effect state and immediately produces silence; the next start begins at step zero.

Tempo changes preserve the musical position and alter its increment at the next render call. Delays retap at the new tempo without a crossfade, which can create a brief discontinuity during abrupt BPM changes. UI automation is sampled at callback boundaries. This is an internal musical clock; it does not implement sample-accurate host automation, external MIDI clock synchronization, or tempo ramps.

## Implemented synthesis and effects

| Track | Voice |
| --- | --- |
| Kick | Sine body with exponential pitch fall, filtered noise transient, and soft drive. |
| Rumble | Low sine/noise excitation plus a separate kick-fed reverb path, low-pass filtering, saturation, and kick-triggered ducking. |
| Acid | PolyBLEP saw/pulse blend, four one-pole stages with nonlinear feedback, envelope-driven cutoff, accents, and monophonic slide. |
| Hypno | Slowly evolving FM with added harmonics, filtering, and a percussive envelope. |
| Metal | Inharmonic ring/FM percussion with a noise component and high-pass coloration. |
| Hats | Noise plus metallic pulse oscillators, high-pass coloration, and a short envelope. |

These are compact original algorithms, not circuit-accurate hardware models. Each track is monophonic. A new trigger generally retriggers its envelope; an Acid step marked Slide glides from an active preceding voice and preserves its phase. Accent raises velocity and additionally increases Acid's filter-envelope movement. Noise uses a per-voice integer PRNG; probability uses a hash of the playback seed, track, scene, and absolute step. Fresh playback and export starts are reproducible for the same project, sample rate, and implementation. Cross-platform floating-point audio is not promised to be bit-identical.

Every track has its own tempo delay and four damped comb-reverb lines, with shared algorithm/settings conventions rather than a single mixed reverb buffer. Keeping these banks separate preserves their source identity for stem rendering. Rumble also receives the synthesized Kick before its track gain/mute, so soloing Rumble retains its kick-driven texture. Muted voices and their effects continue advancing; mute/solo affect the smoothed output gain.

The stereo output passes through DC removal, equal-power panning, track summing, smoothed master gain, and a bounded memoryless saturator. The final transfer is `0.985 * x / (1 + abs(x))`, with input scaled by `master * 1.55`. Finite output remains strictly inside full scale. This is a soft clipper, not a lookahead mastering limiter or a true-peak meter.

## Control meanings

- Volume, master, tone, decay, drive, send, probability, and velocity use normalized 0–1 values. Pan is −1 left to +1 right, with equal-power center attenuation. Mute takes precedence over solo.
- Gain, pan, drive, sends, master, and tone targets use short smoothing; the base one-pole time constant is 8 ms. Tone locks add voice-level smoothing and remain active until the next trigger chooses another lock or returns to track tone.
- A step tone/cutoff lock of −1 is disabled; 0–1 overrides that voice's tone-derived timbre. Acid/Hypno use it for filter/FM coloration, while percussion maps it to its synthesis brightness. Effect tone remains a track control.
- Decay is converted to instrument-specific exponential envelope times at note-on. It is not a shared duration in seconds. Drive controls nonlinear coloration, and Send feeds the delay/reverb paths; Rumble always has some kick-reverb input.
- Arrangement energy applies a velocity multiplier from 0.65 to 1.0. It does not continuously ride master gain. Key, scale, style, complexity, acid, and density primarily influence generation; they are not independent live audio processors.

For a stem, the engine still advances every voice, event, effect, and ducking detector, then includes only the selected track before the master stage. Each exported stem receives the same nonlinear master treatment. Adding the six stem files will therefore differ from the master file; disable or redesign that nonlinear stage if exact additive reconstruction is required.

## Real-time boundaries and validation

`render()` performs no heap allocation, file I/O, mutex acquisition, project serialization, or GUI calls. Buffers and event storage are bounded. The renderer handles 44.1, 48, and 96 kHz; preparation defensively bounds supplied rates to 8–192 kHz. Export uses the same engine. Small feedback values are cleared to prevent denormal tails, and the JUCE device callback also disables denormals.

Stopping performs a one-time clear of the preallocated effects. That is allocation-free but costs work proportional to buffer size. At 96 kHz the delay/reverb storage is roughly 10 MiB. Trigonometric synthesis and per-sample filters still consume CPU; this project makes no measured worst-case execution-time guarantee. Device buffers, drivers, simultaneous export, and machine load determine practical live latency and dropout risk. Sample-rate preparation, engine destruction, and concurrent direct mutation of an engine must remain outside an active render call.

The test executable exercises deterministic block partitioning, independent stems, bounded finite output at supported export rates, tempo/scene changes, stop behavior, callback allocation tracking, project validation, and WAV formats. Those checks establish functional properties, not long-duration hardware performance certification. Meter peak and RMS are block sample measurements, not integrated LUFS or intersample true peak.

## Framework boundary

The no-allocation/no-lock claim is scoped to DARKFORGE Engine::render and its application callback body. JUCE AudioDeviceManager's wrapper has its own callback lock and reusable temporary buffer management. A device reconfiguration can therefore contend outside the engine. This first version does not claim a formally lock-free path through every JUCE/driver layer. Change audio devices while stopped; qualify real hardware and drivers separately.

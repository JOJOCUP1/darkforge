# DARKFORGE user guide

## Create and generate

The application opens a fully editable original F Phrygian Hybrid pattern bank at 142 BPM. No audio begins until PLAY is pressed. AUDIO / MIDI opens the native JUCE device selector. WASAPI shared/exclusive and ASIO backends are compiled; available choices depend on drivers. Choose a conservative buffer size first. Settings are session-only in this version.

The left panel controls procedural generation. Choose Hypnotic, Raw, Acid, Industrial, Hard or Hybrid; key; scale; seed; energy; darkness; complexity; acid intensity; percussion density; tension. GENERATE deterministically rebuilds eight scenes and a default energy arc. The same seed and controls produce the same material. MUTATE derives local variations from the current pattern content and seed while retaining locked material. The stored seed stays unchanged. Use UNDO to recover the original.

Energy, darkness and tension also influence synthesis; swing applies live. Density, complexity, key, scale and acid intensity primarily take effect when you generate. After drawing a custom energy curve, use playback or mutation: GENERATE deliberately rebuilds its default arrangement and curve.

## Pattern editing

Each scene contains six tracks: KICK, RUMBLE, ACID, HYPNO, METAL and HATS. Each track has its own pattern length (including 16/32/64 steps and short polymeters). The page selector reveals steps 17–32,33–48,49–64. Unused steps are dimmed.

- Click a step to enable/disable it; drag to paint enabled steps.
- Right-click selects a step without changing it.
- Shift-click adds accent. Alt-click adds slide. Ctrl-click locks against generation.
- Click a track name to select its sound. M mutes, S solos, L locks the whole track against generation. Multiple solos are allowed.
- The selected-step controls edit MIDI note, velocity, probability, microtiming (fractions of a sixteenth), and per-step tone lock. Tone lock -1 means off;0–1 sets the locked tone. Accent affects synthesis; slide is legato on the acid voice.
- PIANO shows a two-octave pitch grid for the selected track. Click to write a note; the NOTE control reaches beyond the visible range. This is a step piano editor, with one trigger per step, not a polyphonic duration editor.
- CLEAR clears the unlocked steps of the selected track. COPY TO NEXT copies all unlocked track/step content into the next scene.

Locks protect against automatic generation/copy/clear. Direct manual editing remains available. LOCK SOUND preserves instrument controls during generation, while track/step locks preserve musical material. All patterns remain saved, including steps beyond the active length.

## Sound and mix

The six original monophonic sound engines include a pitch-envelope kick, kick-fed ducked rumble, accent/slide acid, FM hypnotic voice, metallic percussion and noise/metal hats. They are deliberately compact instruments, not exhaustive recreations of the requested future synthesis labs.

Select a track and use TONE, DECAY, DRIVE, SPACE SEND, LEVEL and PAN. TONE changes instrument-specific timbre; each track has stereo delay/reverb returns. Mute/solo and level apply to the entire track including its effects. The rumble can be fed by the raw kick signal even if the kick is muted. The master has smooth saturation; this is a protective ceiling, not a mastering loudness guarantee.

## Arrange and direct energy

Draw the ENERGY DIRECTOR curve. Each point is one section; choose the section count and bars per section. Click the scene number below a point to cycle through scenes 1–8; right-click cycles backward. FOLLOW ARRANGEMENT makes playback follow those sections in a loop. Section energy affects event intensity in the engine; inspect the architecture document for the precise behavior.

Without FOLLOW ARRANGEMENT, the selected scene loops. While running, a scene button selects its editing view immediately and queues its audio launch at the next bar. The bottom transport text shows the currently sounding scene. Polymeter phase continues across scene changes; a scene switch does not restart each pattern. Stop returns to the beginning.

## Duo performance and MIDI

Performer A controls the acid/hypnotic tone pair. Performer B controls metallic/hats drive. These target different tracks, so the two macros do not compete for the same parameters. Default incoming controls are CC 74 and CC 71. LEARN A/B captures the next MIDI CC; mapping a CC already assigned to the other zone unassigns it there. Mappings are session-only. This is an initial division of control, not a networked multi-user permission system.

Enable your MIDI input in AUDIO / MIDI. MIDI STEP REC writes incoming note-on pitch/velocity to the selected track at the current transport step (message-thread quantization). It is pattern recording, not sample-accurate live MIDI monitoring. MIDI clock synchronization, arbitrary parameter learn, and live performance audio recording are not implemented.

Keyboard: Space plays/stops; Escape panics;1–8 selects scenes; Ctrl+Z/Y undo/redo; Ctrl+S/O save/open. Keyboard shortcuts do not steal text input while a text field is focused. PANIC stops and silences on the next audio callback; it is abrupt and can click.

## Groove DNA

Select a source pattern and click GROOVE DNA to analyze its active-step density, mean velocity, offbeat share and odd-step microtiming. The app transfers those statistics to unlocked material across the bank. This is deterministic statistical rhythm variation, not audio analysis or machine learning.

## Save, recover and undo

SAVE writes a readable versioned .darkforge JSON project. Existing files retain one .bak previous version. OPEN validates the entire document before replacing the current project. The last 40 edit checkpoints are kept in memory for undo; redo survives until another edit.

Every 30 seconds while edits exist, the app writes Recovery/Autosave.darkforge beside the executable. RECOVER opens it; the prior autosave may be in .bak. On normal exit, dirty projects are also autosaved. Keep the portable folder writable. Projects contain synthesizer parameters and notes, so there are no external samples to go missing. Project filenames may contain Unicode. Device settings, learned MIDI mappings, editor selection, and undo history are not saved.

## Export

Choose 44.1,48 or 96 kHz;16-bit PCM,24-bit PCM or 32-bit float; and the number of bars. Include stems adds six named WAV files. EXPORT WAV opens a path dialog and runs rendering on a worker thread while playback remains usable. Export captures the project at the moment rendering starts; later edits affect playback but not that export. CANCEL leaves earlier output files unchanged.

The engine used by export is the same as playback. Fixed seed, sample rate and starting state produce reproducible audio on the tested build. Integer formats use deterministic TPDF dither. Float uses IEEE float WAV. Exported length is exactly the requested musical bar duration rounded to the nearest sample; reverb tails are not appended or crossfaded. Stems honor the current mute/solo settings, so excluded tracks export as silence. Stems each pass through master saturation, so their sum is not identical to the saturated master. Start from stereo master if exact mix preservation matters.

The completion status reports sample peak, unweighted RMS dBFS and clipped-sample count. It does not report LUFS or oversampled true peak. Musical quality, listening fatigue, interface suitability and hardware dropout resistance need human listening and device testing before serious performance use.




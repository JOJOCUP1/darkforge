# DARKFORGE project format, version 1

A `.darkforge` file is UTF-8 JSON with required root fields `"format": "DARKFORGE"` and `"version": 1`. The loader rejects unsupported versions, invalid JSON, missing fields, wrong types, wrong array lengths, nonfinite numbers, and values outside the ranges below. It validates into a separate candidate before replacing the current project. Files larger than 8 MiB and nesting deeper than 24 levels are rejected. Extra fields are ignored for forward-compatible metadata, but an unknown version is never silently upgraded.

## Saved fields

| Scope | Fields and ranges |
| --- | --- |
| Composition | `seed`: unsigned 32-bit integer; `bpm`: 120–180; `key`: 0–11, where C=0; `scale`: 0 Minor, 1 Phrygian, 2 Dorian, 3 Minor pentatonic; `style`: 0 Hypnotic, 1 Raw, 2 Acid, 3 Industrial, 4 Hard, 5 Hybrid |
| Controls | `energy`, `darkness`, `complexity`, `acid`, `density`, `tension`, `master`: 0–1; `swing`: 0–0.49 |
| Arrangement | `arrangement`: boolean; `sections`: 1–32; `barsPerSection`: 1–16; `scenes`: exactly 32 integers, each 0–7; `energyCurve`: exactly 32 values, each 0–1 |
| Tracks | Exactly 6, in order Kick, Rumble, Acid, Hypno, Metal, Hats. Each contains boolean `mute`, `solo`, `locked`, `soundLocked`; `volume`, `tone`, `decay`, `drive`, `send` in 0–1; `pan` in −1–1; and exactly 8 `patterns`. |
| Patterns | Integer `length`: 1–64, plus exactly 64 `steps`. Inactive steps beyond the current length are saved, so later extending a pattern can reveal preserved edits. |
| Steps | Boolean `active`, `accent`, `slide`, `locked`; integer MIDI `note`: 0–127; `velocity`, `probability`: 0–1; `microtiming`: −0.49–0.49 steps; `cutoffLock`: −1 for no override, otherwise 0–1. |

Floating-point values are written with enough precision for lossless float round trips. Programmatic invalid values are sanitized before serialization. Loading invalid values rejects the file with a field path in the error instead of silently changing it. The file does not persist audio device configuration, temporary MIDI-learn assignments, export-dialog settings, undo history, current playhead position, or selected editor cells. Pattern, sound, mix, and arrangement state are fully saved.

## Saving and recovery

Saving writes and flushes a temporary sibling file first. If a project already exists, DARKFORGE copies it through a temporary sibling into `<project filename>.bak`, then replaces the main project using JUCE's filesystem replacement API. A failed backup prevents replacing the main file. Each successful replacement keeps one previous version, rather than an unlimited history.

For recovery, first copy a `.bak` file to a new name ending in `.darkforge`, then open the copy. This keeps the original backup available for comparison. The application's separate `Recovery/Autosave.darkforge` is also an ordinary version-1 project; its location and autosave timing are managed by the UI.

Temporary files are created on the same filesystem as the target to support atomic replacement. Atomicity and durability ultimately depend on the filesystem and operating system; a successful flush/replacement is not a guarantee against hardware failure or a filesystem that lacks reliable atomic rename semantics. Retain independent backups for important performances. The application reports save errors and leaves the current in-memory session available.

Locks protect material from generation, mutation, and groove transfer. Direct manual editing remains possible. A track lock preserves the complete track; a sound lock preserves its mixer and synthesizer parameters while permitting pattern generation; a step lock preserves every field of that step.

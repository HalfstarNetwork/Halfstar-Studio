# Roadmap

What is being worked on, branch by branch and chapter by chapter. A chapter is merged into `main`
when its self-tests pass. Ideas and priorities are open to discussion in the
[issues](https://github.com/HalfstarNetwork/Halfstar-Studio/issues).

Legend: `[x]` done, `[~]` in progress, `[ ]` planned.

The engine, automation, loudness, exports and the next effects (de-esser, transient shaper, phaser,
tremolo) are planned in `feat/pro-workflow`, and are left out here.

## `feat/sampling` — Sampling and beatmaking

### Chapter 1 — The sampler of a beatmaker

- [x] The tempo and the key of a sound are heard in the sound itself, not only read in its name
- [x] Sampler: End, Loop (forward, back and forth), Loop start, Crossfade
- [x] Waveform: zoom, handles for the start, the end and the loop, slices moved, added and deleted by hand
- [x] Find the root note of a sound
- [x] Edit a sound: crop, normalize, reverse, fades, remove silence; the original file is never changed
- [x] Audio clips: tempo of the loop shown and corrected (detect, half, double), reverse, key of the project
- [x] Slice an audio clip to a new sampler track, with the notes that play it back
- [x] `--selftest-sampling`, run by CI

### Chapter 2 — From audio to notes

- [ ] Plugin: writes the notes of a voice, a bass or a melody that was recorded

### Later

- [ ] Shortcuts that can be changed
- [ ] Save a project as a template
- [ ] Find the sounds that a project is missing
- [ ] Drum pads: sixteen sounds on one track
- [ ] Granular instrument

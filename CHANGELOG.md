# Changelog

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow the year: `<year>.<major>.<patch>`.

## [2026.0.1] — Beta — 2026-12-21

### Added
- Documentation website (docs/, published with GitHub Pages) and Help › Documentation
- Settings: accent colour, font (Inter or system), text size, interface scale, editing and startup options
- IntelliJ-style title bar with larger controls and a project switcher; the frameless window keeps native resizing, snapping and shadows (QWindowKit)
- Universal tracks: each track is a sequencer row, an arrangement lane and a mixer strip; clips with linked copies; a loop section instead of Pattern/Song modes (older projects are converted)
- Custom title bar with the menus and the transport; every panel and every instrument is a closable tab (Window menu)
- Flat light and dark themes that follow the system and switch live
- Plugin architecture (`Plugins/`): built-in instruments and effects are native VST3 plugins built with the Halfstar Plugin Kit; composition tools, MIDI, MP3 export, sound libraries, presets and templates are plugins that can be turned on and off in *Tools › Plugins*
- Sound libraries for hip-hop, electronic, pop & R&B, lo-fi and ambient, synthesized from code at build time
- Starter templates by category and genre: Trap, Drill, Boom bap, Afrobeats, House, Techno, EDM, Pop, R&B, Lo-fi, Ambient, Basic
- Chord mode, arpeggiator, humanize, quantize, legato, hi-hat and kick generators
- MIDI keyboards (live play and recording), MIDI file import and export
- Preset library with favorites and user presets
- Project library with home screen, autosave, versions, tags and notes
- Startup splash screen, command palette, settings window, GitHub Sponsors prompt
- Single-file installer and auto-updating launcher
- Docked, tabbed interface: Browser, Arrangement, Piano roll, Sequencer, Mixer, Instrument
- Step sequencer with rolls, velocity and swing
- Piano roll with scales, slides, velocity and copy/paste
- Arrangement with pattern clips, tempo-stretched audio clips and automation
- Built-in instruments: sampler (with slicing), 808, subtractive synth
- Built-in effects: EQ, sidechain compressor, reverb, delay, saturation, filter, limiter, chorus
- VST3 plugin hosting (instruments and effects)
- Vocal recording
- WAV, MP3 and stem export
- Undo/redo, 4 themes, layout-independent computer-keyboard piano
- Original drum kit generated on first launch, and a demo project
- Automatic download of Qt and all dependencies by CMake
- GitHub Actions builds for Windows and Linux with an export smoke test

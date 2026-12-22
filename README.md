<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="resources/icons/banner-light.png">
    <img src="resources/icons/banner-dark.png" alt="Halfstar Studio" height="150">
  </picture>
</p>

<p align="center">
  <b>A free, open-source music production workstation for every genre.</b><br>
  Make music from start to finish: drums, bass, melodies, arrangement, mixing, vocals and export.<br>
  <sub>Version 2026.0.3 · Beta</sub>
</p>

<p align="center">
  <a href="https://github.com/HalfstarNetwork/Halfstar-Studio/actions/workflows/build.yml"><img src="https://github.com/HalfstarNetwork/Halfstar-Studio/actions/workflows/build.yml/badge.svg" alt="Build"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-Apache%202.0-fc6478" alt="Apache 2.0 license"></a>
  <img src="https://img.shields.io/badge/platform-Windows%2010%2F11-8558fe" alt="Windows">
  <img src="https://img.shields.io/badge/C%2B%2B-20-15151d" alt="C++20">
</p>

<p align="center">
  <img src="docs/images/arrangement-dark.webp" alt="Halfstar Studio screenshot" width="900">
</p>

<p align="center"><b><a href="https://halfstarnetwork.github.io/Halfstar-Studio/">Documentation</a></b> · <a href="https://github.com/HalfstarNetwork/Halfstar-Studio/releases/latest">Download</a></p>

---

## Why Halfstar Studio?

- **Easy to learn**: one window, editors organized in closable tabs (no floating windows to lose), tooltips everywhere and starter projects ready to play.
- **Made for every genre**: starter projects, sound packs, instrument presets and grooves for trap, drill, phonk, boom bap, afrobeats, amapiano, reggaeton, jersey club, house, UK garage, techno, drum & bass, dubstep, synthwave, pop, R&B, lo-fi and ambient; scale snapping so you never hit a wrong note, sidechain, and stem export.
- **Free and open**: Apache 2.0 licensed, no subscription, no account needed.
- **Built from plugins**: instruments and effects are real **VST3** plugins (use them in other DAWs too), and tools, file formats, sound libraries, presets and templates are plugins you can turn on and off — like engine plugins in Unreal. Your own VST3 plugins load right next to them.

## Features

Everything is organized in **tracks**: one track is a row of the Sequencer, a lane of the Arrangement and a strip of the Mixer — no separate patterns, channels and inserts to keep in sync.

| Tab | What you can do |
|---|---|
| **Sequencer** | Program drums step by step on the loop section, rolls (x2, x3 triplet, x4, x6, x8), velocity with the mouse wheel, swing, chance per step, one-click grooves by style, volume and pan on every row, rows with their own length (polymeter) |
| **Score** | The same notes on staves, as on paper: write with the mouse, the letters or a MIDI keyboard; chords, two voices, triplets, drums, dynamics, piano and full scores; PDF and MusicXML (MuseScore, Sibelius, Dorico…) |
| **Piano roll** | Draw melodies and bass lines on the same bars as the Sequencer, triplet grids, scale highlighting and snapping, slides, chords and their names, split, join and mute, arpeggiator, ghost notes, and chords, basslines and melodies written in key by style |
| **Chords** | The chords of a track as cards, read from its notes: choose others with a click, see which ones follow well, voicings, rhythms, progressions by mood |
| **Lyrics** | The words of the song with its music: syllables and rhymes as you type, a rhyme finder (English and French), lines timed with one key, a prompter to sing them, a sheet with the chords of the song, LRC, subtitles and ChordPro |
| **Arrangement** | Clips on each track, linked copies (edit one, all follow) or independent ones, audio loops stretched to the tempo, recordings brought to the grid, automation lanes with curves and steps, or written by moving the knobs while the song plays, loop section, named song sections, duplicate or insert bars on every track |
| **Live** | The clips of the song in a grid, launched by hand and always in time, alone or by whole scenes; what you play can be kept in the Arrangement |
| **Voice** | The notes that are sung in a recording, moved one by one: wrong notes, vibrato, harmonies, with the timbre of the singer |
| **Mixer** | One strip per track plus the master, buses and sends, up to 32 effects per track, live spectrum, curves to drag in the equalizers and the compressor, loudness (LUFS) and true peak, a reference song to compare with, plugin delay compensation |
| **Control** | Eight macros that move several settings at once, LFOs in time with the song on any knob, knobs of MIDI controllers |
| **Instruments** | Each instrument opens in its own tab |
| **Browser** | Sounds and instruments by style, search, favourites, similar sounds, loops heard at the tempo and in the key of the project, drag and drop, VST3 plugins |
| **Community** | Packs, plugins and free VST3s from inside the app, open to contributions ([docs/registry](docs/registry/README.md)) |
| **Sharing** | Exports to SoundCloud and Google Drive, project backups |

Every panel is a tab of the same window, can be closed and brought back from the **Window** menu, and the title bar holds the menus and the transport.

**Sampler** (core): one-shot, sustained or looped (forward, back and forth, with a crossfade), reverse, filter, envelope, "cut itself" for hi-hats, slices in 4/8/16 parts, by transient detection or by hand, start, end and loop on a waveform that zooms, tuning to the note it hears.

**Drum pads** (core): sixteen sounds on one track with their own settings and choke groups, kits from every sound pack, one row per pad in the Sequencer, playable with a pad controller.

**SoundFont** (core): plays SoundFont (`.sf2`, `.sf3`) and SFZ files, with their key and velocity zones, loops, envelopes, filters, round robins and articulations.

**Loops**: the tempo and the key of a sound are heard in the sound itself; tune it to the project, reverse it, or slice it to a sampler track.

**Built-in plugins** (`Plugins/`, all enabled by default — *Tools › Plugins*):

| Category | Plugins |
|---|---|
| **Instruments** (VST3) | **Halfstar Synth** — 2 oscillators + sub + noise, up to 7 unison voices, filter with envelope · **Halfstar 808** — punch, glide, drive, click · **Halfstar Acoustic** — ten recorded instruments (CC0): piano, guitar, strings, flute, trumpet, harp… · **Halfstar FM** — organs, electric pianos, log drums, wobble basses · **Halfstar Wave** — ten wavetables that change shape while they play, two oscillators, LFOs and envelopes to move them · **Halfstar Macro** — sixteen models based on the open-source Plaits engines · **Halfstar Granular** — turns any sound into clouds of grains, frozen pads and textures |
| **Effects** (VST3) | EQ, Parametric EQ (eight bands on the live spectrum), Compressor (with sidechain), Reverb, Rooms (convolution: thirteen places, from a vocal booth to a church), Delay (tempo-synced, ping-pong), Saturation, Filter, Limiter, Chorus, Phaser and flanger, Tremolo and auto-pan, Transient, De-esser, Pitch Correct, Multiband, Pump, Gate, Time (half-time, stutter, reverse, tape stop), Stereo, Doubler, Utility, Noise Gate, Denoise (noise reduction), Smooth (harsh resonances), Dynamic EQ, Tuner, Vocoder, Amp (guitar and bass, with speakers), and Tape, Space, Console and Crusher (based on Airwindows) |
| **Tools** | **Compose Tools** — chord mode, arpeggiator, humanize, quantize, legato, hi-hat and kick generators · **Songwriter** (off by default) — chord progressions, basslines and melodies by style, strum, chop, transform · **Grooves** — drum grooves by style · **Chords** — chords as cards, voicings, rhythms · **Lyrics** — words, rhymes and prompter · **MIDI** — MIDI keyboards, `.mid` import/export · **Audio to Notes** — hum a melody or beatbox a rhythm and get the notes · **MP3 Export** · **FLAC Export** |
| **Content** | Fifteen sound packs, most made for one style, with drums, loops and instrument presets (every sound synthesized from code, 100% original) · Factory presets · Starter and genre templates |

**Starter templates** by category: *Beats* (Trap, Drill, Phonk, Rage, Boom bap, Afrobeats, Amapiano, Jersey club), *Electronic* (House, Techno, Hard techno, EDM, UK garage, Drum & bass, Dubstep), *Songs* (Pop, R&B, Reggaeton, Synthwave), *Chill* (Lo-fi, Ambient), *Start* (Basic, Empty).

**Also included**: project library with autosave and versions, your own templates, a search for sounds that moved, vocal recording with count-in, Capture (keeps what you just played, even without recording), tap tempo, tempo changes, time signatures (3/4, 6/8, 7/8…), metronome, unlimited undo/redo, **WAV** (16/24/32-bit), **FLAC** (16/24-bit), **MP3** (up to 320 kbps) and **stem** export of the song or a seamless loop, at the loudness of streaming services, command palette (`Ctrl+K`), dark and light themes, and a computer-keyboard piano that works on QWERTY, AZERTY and QWERTZ.

## Download

Download **HalfstarStudioSetup.exe** from the [latest release](https://github.com/HalfstarNetwork/Halfstar-Studio/releases/latest) and run it. Halfstar Studio keeps itself up to date. The [documentation](https://halfstarnetwork.github.io/Halfstar-Studio/) explains every part of the app.

Development builds of every push to `main` are available from the [latest successful run](https://github.com/HalfstarNetwork/Halfstar-Studio/actions/workflows/build.yml?query=branch%3Amain+is%3Asuccess) (**HalfstarStudio-windows-x64** artifact).

## Building from source (Windows)

The only requirement is **Visual Studio 2022** with the *Desktop development with C++* workload. Everything else (Qt, audio libraries, VST3 SDK) is **downloaded automatically** by CMake.

```bat
git clone https://github.com/HalfstarNetwork/Halfstar-Studio.git
cd Halfstar-Studio
build.bat
```

The first build takes a few minutes while Qt is downloaded (only once). The application ends up in `build\msvc\bin\Release\Halfstar Studio.exe`.

You can also open the folder in Visual Studio (*File › Open › Folder*): the **Windows (Visual Studio 2022, x64)** preset is picked up automatically.

<details>
<summary>More build options</summary>

```bash
# Command line
cmake --preset windows-msvc
cmake --build --preset windows-msvc

# Use an existing Qt installation
cmake --preset windows-msvc -DHALFSTAR_DOWNLOAD_QT=OFF -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64

# Without VST3 or MP3 support
cmake --preset windows-msvc -DHALFSTAR_WITH_VST3=OFF -DHALFSTAR_WITH_MP3=OFF

# Linux (system Qt: sudo apt install qt6-base-dev qt6-base-private-dev libasound2-dev)
cmake --preset linux && cmake --build --preset linux
```
</details>

## Getting started

1. **Home**: pick a starter template (or Basic / Empty).
2. **Sequencer**: click the cells to place kicks, claps and hi-hats on the loop section. Right-click a step to add a *roll*.
3. **Piano roll**: select a track and press F7 to draw melodies and bass lines on the same bars.
4. **Arrangement**: Ctrl+D duplicates a clip as a linked copy. Drag the lower part of the ruler to set the loop section; turn looping off to play the whole song.
5. **Mixer**: effects, buses and sends. **File › Export**: WAV, FLAC, MP3 and stems.

The usual keys; change them in *Settings › Shortcuts*, or take those of FL Studio, Ableton Live or Logic Pro:

| Shortcut | Action |
|---|---|
| `Space` | Play / stop |
| `Ctrl+Z` / `Ctrl+Y` | Undo / redo |
| `Ctrl+S` | Save |
| `Ctrl+E` | Export |
| `Ctrl+F` | Search sounds and instruments |
| `Ctrl+Shift+C` | Capture what you just played |
| `F5` `F6` `F7` `F9` `F8` `F4` | Arrangement, Sequencer, Piano roll, Mixer, Browser, Control |
| Bottom letter row | Play the selected instrument (white keys from C, black keys on the row above) |
| Top letter row | One octave higher |

## Styles

Settings › Appearance › Style switches between **Modern** (flat controls), **Analog** (metal knobs and console faders, like real studio gear; buttons and menus stay modern) and **Glass** (rounder controls, translucent menus and windows, in the spirit of macOS 26).

You can make your own style: a small `.qml` file that sets how knobs, faders and sliders look and, optionally, the interface colours. **New style…** writes one to `Music/Halfstar Studio/Styles` and opens it; **Import a style…** copies a file there. Example: [`examples/styles/Night console.qml`](examples/styles/Night%20console.qml).

```qml
import Halfstar.Style 1.0

Style {
    name: "Night console"
    knob: "analog"; fader: "analog"; slider: "analog"   // or "flat"
    glass: false                                        // true: rounder controls, translucent menus
    knobCap: "#1e2a3a"; faderCap: "#6d7f99"
    accent: "#ff9f1a"        // also: window, panel, panelAlt, field, border, text, textDim, control, menu
}
```

## Trackpad

In the Arrangement, Piano roll and Sequencer: scroll with two fingers in any direction, pinch (or Ctrl + wheel) to zoom around your fingers, double-tap with two fingers to reset the zoom (macOS). A three-finger swipe changes tab where the system passes it to apps; `Ctrl+Tab` / `Ctrl+Shift+Tab` do the same from the keyboard.

## Architecture

```
src/                 the core
├── core/            project model, parameters, project library, plugin manager, extension points
├── audio/           real-time engine (sequencer, mixer, recording, export), sampler
├── vst/             VST3 host
├── net/             online accounts (OAuth), the Halfstar account, community registry, archives
├── quick/           Qt Quick back end: controllers and painted editors (arrangement, sequencer, piano roll, mixer)
├── qml/             the interface in QML: window, title bar, panels, dialogs
└── ui/              theme, icons, track actions and the splash screen
Plugins/             everything else, as plugins (see Plugins/README.md)
├── SDK/             Halfstar Plugin Kit: VST3 wrapper, parameter tables, DSP, sound generator
├── Instruments/     native VST3 instruments
├── Effects/         native VST3 effects
├── Tools/           editor modules
└── Content/         sound libraries, presets, templates
```

The audio engine runs on its own thread (miniaudio / WASAPI). Native instruments and effects are loaded through the same VST3 host as third-party plugins. The interface is written in Qt Quick (QML); the editors with many notes and clips are painted in C++ items. Panels edit the project under a lock, and every completed action is recorded in the undo history. The `--export <file> [--template <id>]` and `--screenshot <file>` command-line options render a starter project or capture the window without user interaction; CI uses them as smoke tests.

## Third-party libraries

| Library | Purpose | License |
|---|---|---|
| [Qt 6](https://www.qt.io) | User interface (Qt Quick / QML) and file dialogs | LGPL v3 |
| [miniaudio](https://github.com/mackron/miniaudio) | Audio I/O, WAV/MP3/FLAC decoding | MIT-0 / public domain |
| [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) | Time-stretching and pitch-shifting | MIT |
| [LAME](https://lame.sourceforge.io) | MP3 encoding | LGPL v2 |
| [VST3 SDK](https://github.com/steinbergmedia/vst3sdk) | VST3 plugin hosting | MIT |
| [QWindowKit](https://github.com/stdware/qwindowkit) | Custom title bar with native window behaviour | Apache 2.0 |
| [Airwindows](https://github.com/airwindows/airwindows) | Tape, Space, Console and Crusher effects | MIT |
| [Plaits](https://github.com/pichenettes/eurorack) (Emilie Gillet) | Synthesis engines of Halfstar Macro | MIT |
| [VSCO 2 CE](https://github.com/sgossner/VSCO-2-CE), [FreePats](https://freepats.zenvoid.org) | Recordings of Halfstar Acoustic | CC0 |
| [CMUdict](https://github.com/cmusphinx/cmudict), [SCOWL](http://wordlist.aspell.net), [FrequencyWords](https://github.com/hermitdave/FrequencyWords) | Words and rhymes of the Lyrics tab | BSD-2-Clause, permissive, CC BY-SA 4.0 (data) |
| [Inter](https://github.com/rsms/inter) | Interface font | SIL OFL 1.1 |

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for details.

## Contributing

Bug reports, ideas, code and sounds are welcome. Please read the [contributing guide](CONTRIBUTING.md).

## License

Halfstar Studio is released under the **Apache License 2.0** ([LICENSE](LICENSE)). The Halfstar name and logos belong to Halfstar.

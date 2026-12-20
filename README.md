<p align="center">
  <img src="resources/icons/logo-dark.png" alt="Halfstar Studio" height="110">
</p>

<p align="center">
  <b>A free, open-source music production workstation for every genre.</b><br>
  Make beats from start to finish: drums, 808s, melodies, arrangement, mixing, vocals and export.
</p>

<p align="center">
  <a href="https://github.com/HalfstarNetwork/Halfstar-Studio/actions/workflows/build.yml"><img src="https://github.com/HalfstarNetwork/Halfstar-Studio/actions/workflows/build.yml/badge.svg" alt="Build"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-Apache%202.0-fc6478" alt="Apache 2.0 license"></a>
  <img src="https://img.shields.io/badge/platform-Windows%2010%2F11-8558fe" alt="Windows">
  <img src="https://img.shields.io/badge/C%2B%2B-20-15151d" alt="C++20">
</p>

<p align="center">
  <img src="docs/screenshot.png" alt="Halfstar Studio screenshot" width="900">
</p>

---

## Why Halfstar Studio?

- **Easy to learn**: one window, docked panels organized in tabs (no floating windows to lose), tooltips everywhere and a demo project ready to play on first launch.
- **Made for every genre**: starter projects and sound libraries for hip-hop, house, techno, pop, R&B, lo-fi and ambient, scale snapping so you never hit a wrong note, sidechain, and stem export.
- **Free and open**: Apache 2.0 licensed, no subscription, no account.
- **Works with your plugins**: load your **VST3** instruments and effects.

## Features

| Panel | What you can do |
|---|---|
| **Sequencer** | Program drums step by step (16 to 128 steps), rolls (x2, x3 triplet, x4, x6, x8), velocity with the mouse wheel, swing, multiple patterns |
| **Piano roll** | Draw melodies and 808 lines, triplet grids, scale highlighting and snapping, slides, ghost notes from other instruments, copy / paste / transpose |
| **Arrangement** | Place patterns, drop audio loops (automatically stretched to the project tempo), split, duplicate, loop, automation curves |
| **Mixer** | 16 inserts + master, volume, pan, mute/solo, meters, up to 8 effects per track |
| **Instrument** | Sampler (with loop slicing), 808 and synth settings, presets |
| **Browser** | Preview sounds, drag and drop, scan VST3 plugins |

**Built-in instruments**
- **Sampler**: one-shot or sustained, reverse, filter, envelope, "cut itself" for hi-hats, slicing into 4/8/16 parts or by transient detection.
- **808**: punch, glide (slide notes or legato), drive, click, presets (drill, distorted, boom bap…).
- **Synth**: 2 oscillators + sub + noise, up to 7 unison voices, filter with envelope, presets (pluck, pad, lead, bell, strings…).

**Built-in effects**: EQ, compressor (with sidechain), reverb, tempo-synced ping-pong delay, saturation (soft, hard, tube, bitcrush), filter, limiter, chorus.

**Also included**: vocal recording, metronome, unlimited undo/redo, **WAV** (16/24/32-bit), **MP3** (up to 320 kbps) and **stem** export, 4 color themes, a computer-keyboard piano that works on QWERTY, AZERTY and QWERTZ, and an original drum kit generated on first launch.

## Download

Every push to `main` is built by GitHub Actions. Open the [latest successful run](https://github.com/HalfstarNetwork/Halfstar-Studio/actions/workflows/build.yml?query=branch%3Amain+is%3Asuccess), download the **HalfstarStudio-windows-x64** artifact, unzip it and run `Halfstar Studio.exe`.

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

1. **Sequencer**: click cells to place kick, clap and hi-hats. Right-click a hi-hat step to add a *roll*.
2. **Piano roll**: select the 808 or the melody in the Sequencer, then draw notes.
3. **Arrangement**: pick a pattern on the left, click in a track to place it, then switch to **Song** mode.
4. **Mixer**: add effects. The master already has a limiter.
5. **File › Export**: WAV, MP3 and stems.

| Shortcut | Action |
|---|---|
| `Space` | Play / stop |
| `Ctrl+Z` / `Ctrl+Y` | Undo / redo |
| `Ctrl+S` | Save |
| `Ctrl+E` | Export |
| `F5` `F6` `F7` `F9` | Arrangement, Sequencer, Piano roll, Mixer |
| Bottom letter row | Play the selected instrument (white keys from C, black keys on the row above) |
| Top letter row | One octave higher |

## Architecture

```
src/
├── core/    Project model, parameters, serialization, undo/redo, starter kit
├── dsp/     Filters, envelopes, oscillators, built-in effects
├── audio/   Real-time engine (sequencer, mixer, recording, export), instruments, samples
├── vst/     VST3 plugin hosting
└── ui/      Qt interface: docked panels, custom-painted widgets, themes
```

The audio engine runs on its own thread (miniaudio / WASAPI). Panels edit the project under a lock, and every completed action is recorded in the undo history. The `--export <file>` and `--screenshot <file>` command-line options render the demo project or capture the window without user interaction; CI uses them as smoke tests.

## Third-party libraries

| Library | Purpose | License |
|---|---|---|
| [Qt 6](https://www.qt.io) | User interface | LGPL v3 |
| [Qt Advanced Docking System](https://github.com/githubuser0xFFFF/Qt-Advanced-Docking-System) | Docked panels and tabs | LGPL v2.1 |
| [miniaudio](https://github.com/mackron/miniaudio) | Audio I/O, WAV/MP3/FLAC decoding | MIT-0 / public domain |
| [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) | Time-stretching and pitch-shifting | MIT |
| [LAME](https://lame.sourceforge.io) | MP3 encoding | LGPL v2 |
| [VST3 SDK](https://github.com/steinbergmedia/vst3sdk) | VST3 plugin hosting | MIT |

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for details.

## Contributing

Bug reports, ideas, code and sounds are welcome. Please read the [contributing guide](CONTRIBUTING.md).

## License

Halfstar Studio is released under the **Apache License 2.0** ([LICENSE](LICENSE)). The Halfstar name and logos belong to Halfstar.

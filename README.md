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

- **Easy to learn**: one window, tabs instead of floating windows, a hint on every button, and starter projects ready to play.
- **Made for every genre**: trap, drill, phonk, afrobeats, amapiano, house, techno, drum & bass, pop, R&B, lo-fi, ambient… each with its sounds, presets, grooves and templates.
- **Complete**: compose, record, arrange, mix and export without buying anything else.
- **Free and open**: Apache 2.0 licensed, no subscription, no account needed.

## What is inside

| To… | You have |
|---|---|
| **Compose** | Step sequencer, piano roll, score and lyrics on the same bars; chords as cards with what follows them well, scales, grooves and arpeggiators; automation, tempo and time signature changes |
| **Record** | Voices and instruments, several inputs at once, takes, timing and pitch corrected by hand or by themselves |
| **Play** | 11 instruments (synths, 808, drum synth, sampler, drum pads, acoustic, SoundFont…), 15 sound packs, note effects, MIDI controllers, a Live tab to launch clips |
| **Mix** | More than 30 effects, buses, groups and sidechain, LFOs and macros on any knob, loudness, meters and a reference song |
| **Finish** | WAV, FLAC, MP3, stems, MIDI and sheet music, at the loudness of streaming services. Two optional plugins open and write .flp and .als projects |
| **Extend** | Your own **VST3** and **VST2** plugins; everything we make is a plugin too, to turn on, off, or [write yourself](Plugins/README.md) |

<p align="center">
  <img src="docs/images/piano-roll-dark.webp" alt="Piano roll" width="445">
  <img src="docs/images/mixer-dark.webp" alt="Mixer" width="445">
</p>

The [documentation](https://halfstarnetwork.github.io/Halfstar-Studio/) explains it all, starting with your first song in ten minutes. At home in another studio? *Settings › Shortcuts* has the keys of FL Studio, Ableton Live and Logic Pro.

## Download

Run **HalfstarStudioSetup.exe** from the [latest release](https://github.com/HalfstarNetwork/Halfstar-Studio/releases/latest) (Windows 10 or 11). Halfstar Studio keeps itself up to date.

## Building from source

With **Visual Studio 2022** and its *Desktop development with C++* workload; everything else is downloaded for you.

```bat
git clone https://github.com/HalfstarNetwork/Halfstar-Studio.git
cd Halfstar-Studio
build.bat
```

The application is in `build\msvc\bin\Release`. Linux, other options and a tour of the code: [CONTRIBUTING.md](CONTRIBUTING.md).

## Contributing

Bug reports, ideas, code and sounds are welcome: read the [contributing guide](CONTRIBUTING.md), and the [roadmap](ROADMAP.md) for what is being made.

## License

**Apache License 2.0** ([LICENSE](LICENSE)). Halfstar Studio stands on [open-source libraries](THIRD_PARTY_NOTICES.md): Qt, miniaudio, the VST3 SDK, Signalsmith Stretch, LAME and others. The Halfstar name and logos belong to Halfstar.

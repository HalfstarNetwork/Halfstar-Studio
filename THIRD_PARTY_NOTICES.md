# Third-party components

Halfstar Studio uses the following components. Those in this table are downloaded at build time and are not stored in this repository; the ones stored here are listed under “Included in this repository”.

| Component | Version | License | Link |
|---|---|---|---|
| Qt | 6.8.3 | LGPL v3 | https://www.qt.io/licensing |
| miniaudio | 0.11.26 | MIT-0 or public domain | https://github.com/mackron/miniaudio |
| Signalsmith Stretch | 1.4.0 | MIT | https://github.com/Signalsmith-Audio/signalsmith-stretch |
| Signalsmith Linear | 0.6.4 | MIT | https://github.com/Signalsmith-Audio/linear |
| RtMidi | 6.0.0 | MIT (with a non-binding notification request) | https://github.com/thestk/rtmidi |
| miniz | 3.0.2 | MIT | https://github.com/richgel999/miniz |
| LAME | 3.100 | LGPL v2 | https://lame.sourceforge.io |
| VST3 SDK | 3.8.0 | MIT | https://github.com/steinbergmedia/vst3sdk |

## Included in this repository

| Component | Used by | License | Source |
|---|---|---|---|
| Airwindows (ToTape6, Galactic, DeRez2, Mackity), © Chris Johnson | Halfstar Tape, Space, Crusher, Console | MIT — `Plugins/SDK/ThirdParty/airwindows/LICENSE` | https://github.com/airwindows/airwindows |
| Plaits and stmlib, © Emilie Gillet | Halfstar Macro | MIT — `Plugins/SDK/ThirdParty/mutable/LICENSE` | https://github.com/pichenettes/eurorack |
| Upright Piano KW, Spanish classical guitar (FreePats) | Halfstar Acoustic | CC0 1.0 (public domain) | https://github.com/freepats |
| VSCO 2: Community Edition (Versilian Studios) | Halfstar Acoustic | CC0 1.0 (public domain) | https://github.com/sgossner/VSCO-2-CE |

Halfstar Studio is not affiliated with these authors. “Mutable Instruments” and “Plaits” are names of the original author's products.
stb_vorbis (public domain, Sean Barrett), which reads the OGG files, is downloaded with miniaudio.

## LGPL libraries

Qt and LAME are **dynamically linked**: they ship as separate DLLs (`Qt6*.dll`, `mp3lame.dll`) next to the executable. You may replace them with your own compatible build, as permitted by the LGPL. Their source code is available at the links above.

## Trademarks

VST is a registered trademark of Steinberg Media Technologies GmbH.

## QWindowKit

QWindowKit (https://github.com/stdware/qwindowkit) gives the main window its custom title bar while keeping native resizing, snapping and shadows. Licensed under the Apache License 2.0. A small build-time patch (`cmake/patches/qwindowkit-wayland.cmake`) lets it build against Qt packages without Wayland support.

## Inter

The Inter typeface (https://github.com/rsms/inter) is bundled as the interface font.
Copyright the Inter Project Authors, licensed under the SIL Open Font License 1.1 — see `resources/fonts/Inter-LICENSE.txt`.

## Bravura

The Bravura music font (https://github.com/steinbergmedia/bravura) draws the signs of the Score plugin.
Copyright © Steinberg Media Technologies GmbH, licensed under the SIL Open Font License 1.1 — see `Plugins/Tools/HalfstarScore/Content/Fonts/Bravura-LICENSE.txt`.

## CMU Pronouncing Dictionary and SCOWL

The Lyrics plugin knows how English words sound from the CMU Pronouncing Dictionary (https://github.com/cmusphinx/cmudict), Copyright © 1993-2015 Carnegie Mellon University, BSD-2-Clause, and how common they are from SCOWL (http://wordlist.aspell.net), Copyright © 2000-2011 Kevin Atkinson, permissive — see `Plugins/Tools/HalfstarLyrics/Content/Words/LICENSE.txt`.

## FrequencyWords

The French words that the Lyrics plugin suggests as rhymes come from FrequencyWords (https://github.com/hermitdave/FrequencyWords), Copyright © 2016 Hermit Dave, made from OpenSubtitles (http://www.opensubtitles.org). The file `Plugins/Tools/HalfstarLyrics/Content/Words/french.txt` is under the Creative Commons Attribution-ShareAlike 4.0 licence (https://creativecommons.org/licenses/by-sa/4.0/); the code of the application is not.

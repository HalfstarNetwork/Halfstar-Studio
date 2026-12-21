# Third-party components

Halfstar Studio uses the following components. They are downloaded at build time and are not stored in this repository.

| Component | Version | License | Link |
|---|---|---|---|
| Qt | 6.8.3 | LGPL v3 | https://www.qt.io/licensing |
| Qt Advanced Docking System | 4.5.0 | LGPL v2.1 | https://github.com/githubuser0xFFFF/Qt-Advanced-Docking-System |
| miniaudio | 0.11.26 | MIT-0 or public domain | https://github.com/mackron/miniaudio |
| Signalsmith Stretch | 1.4.0 | MIT | https://github.com/Signalsmith-Audio/signalsmith-stretch |
| Signalsmith Linear | 0.6.4 | MIT | https://github.com/Signalsmith-Audio/linear |
| RtMidi | 6.0.0 | MIT (with a non-binding notification request) | https://github.com/thestk/rtmidi |
| miniz | 3.0.2 | MIT | https://github.com/richgel999/miniz |
| LAME | 3.100 | LGPL v2 | https://lame.sourceforge.io |
| VST3 SDK | 3.8.0 | MIT | https://github.com/steinbergmedia/vst3sdk |

## LGPL libraries

Qt, Qt Advanced Docking System and LAME are **dynamically linked**: they ship as separate DLLs (`Qt6*.dll`, `qtadvanceddocking-qt6.dll`, `mp3lame.dll`) next to the executable. You may replace them with your own compatible build, as permitted by the LGPL. Their source code is available at the links above.

A small build-time patch is applied to Qt Advanced Docking System (`cmake/patches/qtads-versioning.cmake`) so its version resource is generated from the pinned version.

## Trademarks

VST is a registered trademark of Steinberg Media Technologies GmbH.

## QWindowKit

QWindowKit (https://github.com/stdware/qwindowkit) gives the main window its custom title bar while keeping native resizing, snapping and shadows. Licensed under the Apache License 2.0. A small build-time patch (`cmake/patches/qwindowkit-wayland.cmake`) lets it build against Qt packages without Wayland support.

## Inter

The Inter typeface (https://github.com/rsms/inter) is bundled as the interface font.
Copyright the Inter Project Authors, licensed under the SIL Open Font License 1.1 — see `resources/fonts/Inter-LICENSE.txt`.

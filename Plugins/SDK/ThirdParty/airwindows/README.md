# Airwindows

Unmodified sources from [airwindows/airwindows](https://github.com/airwindows/airwindows)
(`plugins/LinuxVST/src`), by Chris Johnson, under the MIT license (see `LICENSE`).

`audioeffectx.h` is ours: a tiny stand-in for the plugin base class these files expect, just
enough to compile them. No VST2 SDK code is involved. `halfstar/kit/Airwindows.h` turns such a
class into a Plugin Kit processor; see `Plugins/Effects/HalfstarTape` for the few lines it takes.

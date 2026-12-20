# Plugins

Most of Halfstar Studio's features live here, as plugins. The application
itself (the `src/` folder) is the core: projects, the sequencer, the mixer, the
audio engine, the VST3 host and the user interface. Everything you make music
*with* — instruments, effects, composition tools, sounds, presets and project
templates — is a plugin.

Built-in plugins are enabled by default. You can turn any of them off in
**Tools › Plugins…**; the change takes effect the next time you start the app.

## Layout

```
Plugins/
├── SDK/                    Halfstar Plugin Kit (shared by every native plugin)
│   ├── Include/halfstar/kit/
│   │   ├── Dsp.h           filters, envelopes, oscillators, delay lines
│   │   ├── ParamSpec.h     parameter tables (one table drives the VST3 parameters and the editor)
│   │   ├── Processor.h     the DSP interface a plugin implements
│   │   └── Vst3Plugin.h    PluginDefinition + HALFSTAR_PLUGIN_MODULE
│   └── Source/Vst3Plugin.cpp   generic VST3 wrapper
├── Instruments/            native VST3 instruments
│   ├── HalfstarSynth/
│   └── Halfstar808/
├── Effects/                native VST3 effects
│   ├── HalfstarEQ/  HalfstarCompressor/  HalfstarReverb/  HalfstarDelay/
│   └── HalfstarSaturation/  HalfstarFilter/  HalfstarLimiter/  HalfstarChorus/
├── Tools/                  editor modules (composition tools, file formats)
└── Content/                sound libraries, preset banks and project templates
```

Every plugin folder has the same shape:

```
<PluginName>/
├── <PluginName>.hsplugin   descriptor (JSON, see below)
├── CMakeLists.txt          how to build it (not needed for content-only plugins)
├── Source/                 code
└── Content/                files shipped with the plugin (sounds, presets, templates)
```

When you build, each plugin is staged next to the executable in
`bin/Plugins/<Category>/<PluginName>/`. Native VST3 plugins are placed in
`Binaries/<Name>.vst3` inside their folder: that bundle is a standard VST3
plugin, so you can also copy it to your VST3 folder and use it in any other
DAW.

## Descriptor (`.hsplugin`)

```json
{
    "FileVersion": 1,
    "Name": "HalfstarReverb",
    "FriendlyName": "Halfstar Reverb",
    "Version": "2026.0.1",
    "Category": "Effects",
    "Description": "Algorithmic stereo reverb with pre-delay and low cut.",
    "CreatedBy": "Halfstar Network",
    "CreatedByURL": "https://halfstar-app.com",
    "License": "Apache-2.0",
    "EnabledByDefault": true,
    "Type": "VST3",
    "Bundle": "Halfstar Reverb.vst3",
    "Provides": ["effect:Reverb"]
}
```

| Field | Meaning |
| --- | --- |
| `Type` | `VST3` (native audio plugin), `Module` (editor feature compiled with the app) or `Content` (files only) |
| `Provides` | Features the plugin brings, e.g. `effect:Reverb`, `instrument:Synth`, `tool:chords`, `format:midi`, `templates`, `sounds`, `presets` |
| `Genres` | Content plugins: genres the content is made for (used to sort templates and sounds) |
| `EnabledByDefault` | Whether the plugin is on for new installations |

Sound libraries and preset banks can also be installed by users: drop a plugin
folder (with its `.hsplugin`) into `Music/Halfstar Studio/Plugins/`.

## Writing a native VST3 plugin

1. Create `Plugins/Effects/MyEffect/` with a descriptor, a `CMakeLists.txt` and
   `Source/`:

   ```cmake
   if(COMMAND halfstar_add_vst3_plugin)
       halfstar_add_vst3_plugin(MyEffect CATEGORY Effects BUNDLE "My Effect"
           SOURCES Source/MyEffect.cpp)
   endif()
   ```

2. Describe the parameters with a `kit::ParamTable` and implement a
   `kit::Processor` (or `kit::InstrumentProcessor` for an instrument).
3. Declare the module:

   ```cpp
   HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
       "My Effect", "Fx", { 0x12345678, 0x9ABCDEF0, 0x0FEDCBA9, 0x87654321 },
       false, false, "",
       [] () -> const halfstar::kit::ParamTable& { return myParams(); },
       [] { return std::unique_ptr<halfstar::kit::Processor>(new MyEffect()); } } })
   ```

   Generate a fresh class ID for each plugin and never change it afterwards:
   hosts use it to find the plugin in saved projects.

The kit handles parameters (automation, text display), state saving, buses,
note events (instruments) and the optional sidechain input. Notes on MIDI
channel 2 are slides (used by the 808).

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
│   │   ├── EqBand.h        a band of an equalizer: filters and curve
│   │   ├── ParamSpec.h     parameter tables (one table drives the VST3 parameters and the editor)
│   │   ├── Processor.h     the DSP interface a plugin implements
│   │   └── Vst3Plugin.h    PluginDefinition + HALFSTAR_PLUGIN_MODULE
│   ├── Include/halfstar/soundgen/  voices, processing and loops for sound libraries
│   ├── Source/Vst3Plugin.cpp   generic VST3 wrapper
│   └── ThirdParty/         open-source DSP used by some plugins (Airwindows, Plaits)
├── Instruments/            native VST3 instruments
│   ├── HalfstarSynth/  Halfstar808/  HalfstarFM/
│   └── HalfstarAcoustic/  HalfstarMacro/  HalfstarWave/  HalfstarGranular/  HalfstarDrum/
├── Effects/                native VST3 effects
│   ├── HalfstarEQ/  HalfstarCompressor/  HalfstarReverb/  HalfstarDelay/
│   ├── HalfstarSaturation/  HalfstarFilter/  HalfstarLimiter/  HalfstarChorus/
│   ├── HalfstarPhaser/  HalfstarTremolo/  HalfstarTransient/  HalfstarDeEsser/
│   ├── HalfstarPump/  HalfstarGate/  HalfstarTime/  HalfstarMultiband/  HalfstarStereo/
│   ├── HalfstarDoubler/  HalfstarUtility/  HalfstarParametricEQ/
│   ├── HalfstarNoiseGate/  HalfstarVocoder/  HalfstarAmp/
│   └── HalfstarTape/  HalfstarSpace/  HalfstarConsole/  HalfstarCrusher/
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
    "Version": "2026.0.3",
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
| `DefaultPreset` | Instruments and effects: preset loaded when one is added |
| `Icon`, `Color` | Instruments and effects: icon (`delay`, `eq`, `bell`… see `src/ui/PluginIcons.cpp`) and colour (`#8f66cc`) of the tile in the Browser; the family gives them when left out |
| `MenuGroup` | Effects: heading in the “add effect” menu (`Tone`, `Dynamics`, `Drive and character`, `Space`, `Rhythm`) |
| `Graph` | Effects: what the graph above the knobs shows (see below) |
| `Options` | Settings the user can change (see below) |
| `Actions` | Menu entries and buttons that open a page or a file (see below) |
| `EnabledByDefault` | Whether the plugin is on for new installations |

Sound libraries and preset banks can also be installed by users: drop a plugin
folder (with its `.hsplugin`) into `Music/Halfstar Studio/Plugins/`.

## Options, menus and buttons

All of this is optional. A plugin with nothing here adds nothing to the interface.

**Options** are declared in the descriptor. Halfstar Studio draws the window (Plugins › Options…, and the Plugins menu), stores the values, and encrypts the secrets:

```json
"Options": [
    { "Id": "private", "Label": "New tracks are private", "Kind": "check", "Default": true },
    { "Id": "quality", "Label": "Usual quality", "Kind": "choice", "Choices": ["320 kbps", "192 kbps"], "Default": "320 kbps" },
    { "Id": "amount", "Label": "Amount", "Kind": "number", "Min": 0, "Max": 100, "Step": 1, "Suffix": " %", "Default": 50 },
    { "Id": "folder", "Label": "Folder", "Kind": "text", "Hint": "Shown under the field" },
    { "Id": "token", "Label": "Access key", "Kind": "secret", "Advanced": true }
]
```

An option that is `Advanced` stays behind a button: most people never need it.

A module reads them with `pluginOption("MyPlugin", "quality")`.

**Actions** appear in the Plugins menu and the command palette, and as a button in the toolbar of an editor when they name a `Place` (`arrangement`, `sequencer`, `pianoroll`). `audioclip` puts them in the Sound menu of audio clips instead. Files-only plugins declare them in the descriptor, to open a web page or a document of theirs:

```json
"Actions": [ { "Text": "How to use this pack", "Icon": "folder", "Open": "Content/Guide.pdf" } ]
```

Modules register theirs, with code:

```cpp
Extensions::get().actions.push_back({ "MyPlugin", "Do it…", "dice", "pianoroll", "Tooltip", [] { doIt(); } });
```

**Sharing destinations** (SoundCloud, Google Drive…) implement `ShareTarget` and are added to `Extensions::get().shareTargets`. `OAuthAccount` handles the sign-in. See `Plugins/Tools/HalfstarSoundCloud`.

Release builds carry the identifiers of the services they are registered with, given by the environment when CMake runs: `HALFSTAR_SOUNDCLOUD_ID`, `HALFSTAR_SOUNDCLOUD_SECRET`, `HALFSTAR_GOOGLE_ID`, `HALFSTAR_GOOGLE_SECRET`. People who use Halfstar Studio then only sign in in their browser.

### Registering Halfstar Studio with Google

Once, by whoever publishes the application:

1. In the [Google Cloud console](https://console.cloud.google.com), create a project and enable the **Google Drive API**.
2. **Google Auth Platform › Branding**: the name, the logo, and the address of the site. **Audience**: *External*, then **Publish app** (while it is in testing, only the accounts you list can sign in).
3. **Data access**: add only `https://www.googleapis.com/auth/drive.file`. It is not a sensitive permission: Halfstar Studio sees the files that it made and nothing else.
4. **Clients › Create client**, of the type **Desktop app**, and download its JSON file.
5. For your own builds, save this file as `secrets/google.json` (git leaves this folder out). For releases, paste it as it is in two secrets of the GitHub repository: `HALFSTAR_GOOGLE_ID` and `HALFSTAR_GOOGLE_SECRET`.

A desktop application cannot hide these identifiers, and Google does not count on it: the sign-in is protected by PKCE. They stay out of the sources so that a copy of the code does not use the name of Halfstar Studio.

To publish a plugin or a pack for everyone, see the [community registry](../docs/registry/README.md).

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
note events (instruments) and the optional sidechain input. Instruments add `bend()` to the key
when they compute a pitch: it is the pitch wheel, in semitones. Notes on MIDI
channel 2 are slides (used by the 808).

That is all: the app reads the parameter table from the plugin itself (the kit exports it), so
the knobs, automation, presets, menus and saved projects work without any change in `src/`. The
name after `instrument:` or `effect:` in `Provides` is the name shown to the user; projects store
it, so never change it. A project that uses a plugin which is missing keeps its settings.

`--selftest-plugins` loads every plugin and plays it with each of its factory presets: run it
before sending a change.

**Presets**: add `"presets"` to `Provides` and put them in `Content/Presets/<name>/`:

```json
{
    "format": "halfstar-preset",
    "kind": "FM",
    "name": "Log drum",
    "type": "Bass",
    "values": { "Ratio 2": 2.0, "Pitch drop": 14.0 }
}
```

`type` sorts instrument presets in the Browser: `Bass`, `Keys`, `Pluck`, `Lead`, `Bell`, `Pad` or
`Strings`. Parameters left out keep their default value. Presets for *any* plugin can live in any
pack: the genre packs carry presets for all the instruments.

**Effect chains**: `Content/Chains/<name>.hschain`, in a plugin that provides `presets`, puts several
effects on a track at once. Each effect is named as in `Provides`, with its settings by name:

```json
{
    "format": "halfstar-chain",
    "name": "Clean bass",
    "type": "Bass",
    "effects": [
        { "effect": "EQ", "values": { "Low cut": 30.0 } },
        { "effect": "Compressor", "values": { "Threshold": -20.0, "Ratio": 4.0 } }
    ]
}
```

`type` is the menu it is in: `Vocals`, `Drums`, `Bass`, `Keys and pads`, `Master`…

**Files**: put them in `Resources/`, call `halfstar_bundle_resources()` in the `CMakeLists.txt`,
and find them at run time with `kit::resourceDir()` (see `HalfstarAcoustic`).

**Airwindows effects** take about twenty lines with `halfstar/kit/Airwindows.h` (see `HalfstarTape`).

**Graph**: an effect can show one above its knobs. Name the parameters it is made of in the descriptor:

```json
"Graph": { "Kind": "eq", "Bands": [
    { "Shape": "Low cut 24", "Freq": "Low cut" },
    { "Shape": "Type 2", "Freq": "Freq 2", "Gain": "Gain 2", "Q": "Q 2" }
] }
```

`Shape` is a shape (`Bell`, `Low shelf`, `High shelf`, `Low cut 12`, `High cut 48`, `Notch`…) or the name of a list parameter whose choices are such names, with `Off` for a band that is not used. Filter the sound with `dsp::EqBand` (`halfstar/kit/EqBand.h`): the curve is drawn with the same code. `--selftest-plugins` checks that both agree.

`{ "Kind": "dynamics", "Threshold": "Threshold", "Ratio": "Ratio", "Makeup": "Makeup", "Knee": 6 }` shows a compressor, `{ "Kind": "filter", "Type": "Type", "Freq": "Frequency", "Resonance": "Resonance", "Mix": "Mix" }` a `dsp::Svf`, `{ "Kind": "bands", "Splits": ["Low split", "High split"], "Gains": ["Low", "Mid", "High"] }` the bands of a multiband effect, `{ "Kind": "decay", "Delay": "Pre-delay" }` how the sound of a reverb dies (its `picture` function gives the level for 0, 60 dB from top to bottom, and the length in tens of seconds for 1: see `HalfstarRooms`), `{ "Kind": "tuner", "Reference": "A is" }` the note given by the meter (its key times 0.375: see `HalfstarTuner`), and `{ "Kind": "reduction" }` only how much the sound is turned down (the meter of the plugin).

**Graph without any code**: the picture can also be measured on the effect itself. A copy of it, with the same settings, is given a sound, and what comes out is drawn again each time a knob turns. One line in the descriptor is enough:

| `Graph` | What is given | What is drawn |
|---|---|---|
| `{ "Kind": "shape" }` | a pure note, as loud as it can be | the wave before and after: distortions, clippers |
| `{ "Kind": "echoes" }` | a click | what comes back on the left and on the right, over the beats: delays, reverbs |
| `{ "Kind": "hit" }` | a drum | its level before and after: transients, compressors |
| `{ "Kind": "level", "Beats": 4, "Follows": true }` | a held note, the song playing | its volume over that many beats. `Follows`: the same at each turn, the place of the song is shown |

**Waves of an instrument**: give a `picture` function to the `PluginDefinition` (it draws one cycle of a wave for the parameters it receives) and list them: `"Graph": { "Kind": "wave", "Waves": [ { "Name": "A", "Position": "Position A" } ] }`. `Position` is the parameter that dragging the picture moves; without it, the picture is only looked at. See `HalfstarWave`.

**Convolution**: `dsp::Convolver` and `dsp::Impulse` (`halfstar/kit/Convolver.h`) apply an impulse response of any length without latency, and go from one to another without a click. `HalfstarRooms` computes its own in a thread, and gives them to the audio thread without ever making it wait.

**The spectrum**: `dsp::Spectral` (`halfstar/kit/Spectral.h`) cuts the sound in frames and gives the power of each frequency; your function answers with a gain for each. Return its `latency()` as the one of the plugin. See `HalfstarDenoise` and `HalfstarSmooth`.

**A sound chosen by the user**: add a `File` to the descriptor, and the editor of the effect has a button for it (a sound can also be dropped on it). The decoded sound comes to `Processor::setSound()`, never on the audio thread. `Param` and `Choice` are the setting to change when a file is chosen. The file is saved with the project, sent to the others in a session, and looked for when it is missing. See `HalfstarRooms` and `HalfstarAmp`.

```json
"File": { "Title": "Impulse response", "Param": "Place", "Choice": "Your own", "Tip": "The sound of a place, recorded" }
```

Instruments can be given a sound in the same way (without `Param` and `Choice`). `"Graph": { "Kind": "sound", "Position": "Position", "Spread": "Spray" }` then shows it above the knobs, with the place that `Position` (0 to 1) points at, and the seconds that `Spread` covers around it. See `HalfstarGranular`.

**Exports**: `ctx.offline` is true while a song is exported. What a plugin usually leaves to another thread must then be done at once, so that the file is the same each time.

**Sidechain**: set `sidechain` in the `PluginDefinition` and add an `Int` parameter whose unit is `track`: it becomes a list of the tracks, and the one that is chosen arrives in `ctx.sideL` and `ctx.sideR`.

## Writing a sound pack

1. Create `Plugins/Content/MyPack/` with a descriptor (`Type: Content`, `Provides: ["sounds"]`,
   and the styles it is made for in `Genres`) and:

   ```cmake
   halfstar_add_sound_library(MyPack CATEGORY Content SOURCES Source/Sounds.cpp)
   ```

2. List the sounds in `Source/Sounds.cpp`. They are rendered during the build:

   ```cpp
   #include "halfstar/soundgen/Genres.h"

   std::vector<halfstar::soundgen::Sound> halfstar::soundgen::sounds() {
       return {
           { "Kicks/Kick Hard.wav", [] { return clip(kick({ 50, 220, 35, 7.f, 0.8f, 3.f, 0.5 }), 1.6f); } },
           { "Loops/My Loop 140 BPM.wav", [] { return loop(140, { { kick({}), "X...X...X...X..." } }); } },
       };
   }
   ```

   Folders become categories in the Browser. A tempo in the file name (`140 BPM`) lets loops follow
   the project. A pack of recorded files needs no code: put them in `Content/Sounds/` and use
   `halfstar_add_content_plugin()`.

## Writing an editor module

A module registers what it adds in `Extensions` (`src/core/Extensions.h`): note tools, chord
shapes, drum grooves, pattern generators, file formats, templates, settings pages. The smallest
examples are `Tools/HalfstarGrooves` (data only) and `Tools/HalfstarSongwriter` (note tools that
follow the chords of the other tracks).

## Writing a note effect

A note effect changes the notes on their way to an instrument, while the song plays (an arpeggiator, chords…).
A module adds a `NoteEffectType` to `Extensions::noteEffects`: an id, a name, the table of its settings with
their `help`, and a function that makes a `NoteProcessor`. The app draws its knobs, saves them, and automates them.

```cpp
class OctaveUp : public NoteProcessor {
    void process(const std::vector<NoteEvent>& in, std::vector<NoteEvent>& out, const std::vector<float>& p, const NoteClock&) override {
        for (NoteEvent e : in) { if (e.on) e.key += 12 * int(p[0]); out.push_back(e); }
    }
};
Extensions::get().noteEffects.push_back({ "octave-up", "Octave up", "Plays higher", "up", "#55a868",
    { { "Octaves", 0, 3, 1, ParamKind::Int, {}, {}, "Pitch", "How much higher" } }, [] { return std::make_unique<OctaveUp>(); } });
```

Every note that is started must be stopped, with the same `voiceTag`: give the notes you add one of your own with
`newTag()`. Plan what comes later with `NoteClock::now`, which never jumps, and place steps on the grid with
`NoteClock::tick`, which goes back when the song loops. `process()` is called by the audio thread: no memory, no
files, no locks. `Tools/HalfstarNoteEffects` has eight of them, and `--selftest-notefx` shows how to test one.

## Adding a tab

A plugin can have its own tabs, among the Arrangement, the Piano roll and the Mixer. They are in the
Window menu and the command palette, and go away when the plugin is turned off. There are two ways.

**One QML file, nothing to compile.** Name it in the descriptor:

```json
"Type": "Content",
"Views": [
    { "Title": "Pad grid", "Icon": "grid", "File": "Interface/PadGrid.qml", "Tip": "Pads to play and write notes" }
]
```

The file has the controls and colours of the app (`import Halfstar.Core`: `Toolbar`, `HButton`, `Theme`…) and
the notes of the selected track in `Notes` (`src/quick/NotesController.h`): `Notes.notes`, `Notes.position`,
`add`, `change`, `remove`, `play`, and `commit("Label")` to make one step of the history. `Canvas` and shaders
draw anything. A complete example is in [`examples/plugins/PadGrid`](../examples/plugins/PadGrid): copy the
folder to your plugins folder (Tools › Plugins › Your plugins folder) and turn it on. As it is a program, such
a plugin is off until its user turns it on, and it cannot be shared as a pack.

**An editor module, for heavier drawing.** A module can draw with C++ at the full resolution of the screen.
`Tools/HalfstarScore`, which writes music on staves, is the one to read:

1. `ScoreView` inherits `CanvasItem` (`src/quick/CanvasItem.h`), which brings scrolling, zoom, trackpads and
   sharp drawing at any scale: implement `contentSize()`, `paintCanvas()` and the mouse functions.
2. `ScoreModule.cpp` registers it with `qmlRegisterType`, loads the plugin's own font from its `Content`
   folder, and adds a `PluginView` whose place is `"tab"` to `Extensions::views`.
3. `Interface/ScorePanel.qml` puts it on screen with its tools.
4. `Notation`, `Engraver` and `MusicXml` know nothing of the interface: they are tested alone
   (`--selftest-score`).

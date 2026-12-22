# Community registry

`index.json` is the list shown in Halfstar Studio under **Tools › Community packs and plugins**. Anyone can add to it with a pull request.

| Kind | What it is | How it is installed |
|---|---|---|
| `pack` | Files only: sounds, presets. No program is accepted, nor interface files (`.qml`) | One click, inside Halfstar Studio |
| `plugin` | A Halfstar plugin that runs code (VST3 built with the [Plugin Kit](../../Plugins/README.md)) | One click, after a warning. The source code must be public |
| `vst` | A VST3 plugin made elsewhere, free or with a free version | A button opens its official page |

## Add a pack

1. Make a content plugin: a folder with `<Id>.hsplugin` and `Content/` (see [Plugins/README.md](../../Plugins/README.md)). Try it in your own plugins folder first.
2. Only put in it what you made, or what its license lets you share. Say which license in the entry: users will use these sounds in their music.
3. Either put the folder in `sources/` (small packs, under 20 MB) and run `python3 tools/registry.py build`, or host the ZIP yourself at an address that never changes (a GitHub release is ideal).
4. Add the entry to `index.json`:

```json
{
  "id": "MyFirstPack",
  "name": "My First Pack",
  "author": "You",
  "kind": "pack",
  "license": "CC0-1.0",
  "genres": ["House"],
  "description": "One sentence about it.",
  "version": "1.0",
  "url": "https://github.com/you/my-pack/releases/download/v1.0/MyFirstPack.zip",
  "size": 1234567,
  "sha256": "fingerprint of the ZIP file"
}
```

5. Run `python3 tools/registry.py check --online`, then open the pull request.

Halfstar Studio only installs a file whose SHA-256 is the one written here, so an archive cannot change after it was reviewed. For a new version, change `version`, `url`, `size` and `sha256`: users see an **Update** button.

Optional fields: `icon` (a name from `src/ui/Icons.cpp`), `color` (`#8f66cc`), `page`, `platforms` (`windows`, `macos`, `linux`), `openSource`, `free`.

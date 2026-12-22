# Changelog

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow the year: `<year>.<major>.<patch>`.

## [Unreleased]

### Added
- Echo: a tape, an analog or a clean delay, with a time for each side, ping-pong, echoes that melt into a cloud, that step back under a voice (Duck), or that are held
- Shimmer: a reverb whose tail climbs, an octave or a fifth at a time
- Punch in and out (right-click the Record button › *Record only the loop section*): the song starts one, two or four bars before, only the loop section is recorded, in place of what the track had there, and everything stops by itself. What was sung before and after stays under the edges of the clip
- VST2 plugins: instruments and effects in the older format (64-bit `.dll`, `.so` on Linux) are listed in *Browser › Plugins* with the others, with their own window, automation, sidechain and settings kept in the project. Plugins that hold many others are opened too, and one that crashes while it is looked at is left out next time
- Meters tab (*Window › Meters*): the stereo image of a track or of the master and whether it survives in mono; its wave over a beat or a bar, always at the same place, with another track behind it (a kick and its 808); its last seconds from bass to treble
- Chords tab (*Window › Chords*): the chords of the selected track as cards, read from its notes. Choose others in the key, or colours from elsewhere, with dots on those that follow well; voicings that move as little as possible, twelve rhythms, a bass note, half bars, and ready-made progressions by mood. All of it is written as notes
- Halfstar Drum: a synth for one drum at a time. Ten of them, from kick to shaker, with the same few knobs (punch, length, colour, noise, click, drive…), played in key or not, drawn as you turn them; eighteen presets. Grooves know which drum it plays
- Note effects, above the knobs of every instrument: Arpeggiator, Chord, Strum, Scale, Note echo, Velocity, Humanize and Key range change the notes on their way to the instrument, while the song plays. What you wrote stays as it is, until you choose *Write to the clips*. Their settings are automated and moved like any other, with 23 presets
- Plugins can add note effects of their own (`NoteEffectType`)
- The tracks are shared between the cores of the processor: bigger songs play without crackles, exports are faster. The sound is the same to the last bit
- Tuner: the note that is played, how far it is from its pitch, and its frequency; from the lowest 808 to a flute, with the A of your choice
- Dynamic EQ: four bands that only move while their frequencies are loud, or while another track plays (room for the kick, for the voice…)
- Record several tracks at once, each from its own input of the sound card: press *Record*, then the red dots of the other audio tracks. Right-click a track › *Record from* to choose its input
- Halfstar account: sign in from the title bar or the welcome screen, in your browser, to see your name and your picture in Halfstar Studio. Optional: everything works without it
- Hear yourself while you record: the headphones next to *Record* send the microphone through the effects of its track. The level of the microphone is shown as soon as recording is armed, and a howl is cut by itself
- Lyrics tab (*Window › Lyrics*): the words of the song next to its music. Syllables and rhymes of each line as you type, in English and in French; press Enter while the song plays to time the lines, or place them on the sections of the Arrangement; a prompter in large letters to sing them, with a count-in; text, LRC and SRT files
- Rhymes beside the lyrics: while a line is written, the words that rhyme with the one before, in English and in French, the most common first; then those that nearly do. A click writes one
- Arrangement: timed lyrics are shown under the bars. Click a line to play from there, drag it to move it
- Exported files say what they are: title, artist (kept for the next songs), tempo, key and lyrics, in MP3, FLAC and WAV; players show the exact length of MP3 files
- Score: timed lyrics are written under the notes, one syllable for each, with hyphens and held syllables; they are in the PDF and in MusicXML files too
- Sheet (*Lyrics › Sheet*): the words on paper with the chords of the song over the syllables where they change, found in what the tracks play, and the chords of the parts without words bar by bar; a capo for guitarists; PDF and ChordPro, which is read too
- Lyrics follow the bars that are inserted, removed or duplicated, and are written together in sessions
- Voice tab (*Sound › Correct its notes one by one*, on an audio clip): the notes that are sung, on a keyboard. Drag a wrong one, bring all of them to the key of the song, calm a vibrato; the timbre of the voice stays
- Denoise: takes away the hiss, the fan and the hum of a room, and leaves the voice. It learns the noise by itself; Listen plays what it takes away
- Smooth: lowers harsh resonances of voices, cymbals and synths, only while they ring
- Plugin Kit: `dsp::Spectral`, to work on the spectrum of a sound
- Tighten the timing of a recording (*Sound* menu of an audio clip): its hits go to the grid (triplets too), fully or halfway. By hand too: double-click the waveform to hold a moment, and drag its triangle
- The launcher updates itself, with the version of the application it installs
- Halfstar Granular: an instrument that turns any sound into a cloud of grains. Freeze a voice into a pad, go through a loop at any speed without changing its pitch, scatter, shimmer; eight presets, and a choir of its own until a sound is dropped on it
- Plugin Kit: instruments can be given a sound, shown above their knobs
- Live tab (*Window › Live*): the clips of the song in a grid. Click one, or a whole scene, and it starts on the next bar and repeats; *Keep what I played* writes your take in the Arrangement. Right-click a clip or a scene to launch it with a pad of a MIDI controller
- The whole song is exported as MIDI, and MIDI songs bring their time signature and changes of tempo
- SoundFont instrument: plays .sf2, .sf3 and .sfz files. Drop one on a track or find it in the Browser, choose the instrument in its list; key and velocity zones, loops, envelopes, filters, sounds that take turns, articulations
- Score: staccato, accents and tenuto, that are heard too; names of the chords in the key, sections of the song, slides; names of the notes in their heads (C D E or Do Ré Mi) to learn to read
- Score: compressed MusicXML files (.mxl) are read; articulations, chords and sections are written to MusicXML
- Reference song (Mixer › Master): switch between your mix and a finished song, as loud as it, with its tone drawn over the spectrum of the mix. It is never exported, shared nor copied into the project
- Rooms and Amp play impulse responses of your own: click the button above the graph, or drop a sound on it. They are saved with the project and shared in sessions
- Tempo changes: right-click the bars of the Arrangement to give another tempo from there, at once or gliding to the next one. Loops are stretched to follow, voices stay as they were sung
- Time signatures: 3/4, 6/8, 5/4, 7/8 and others, next to the tempo. The editors, the metronome, the count-in, the grooves, Songwriter, the Score and the plugins count with them
- Rooms: a convolution reverb. Thirteen places (vocal booth, bedroom, studio, club, concert hall, church, plate, spring, reversed, gated…) whose size, walls and distance can be changed; it steps back while the sound plays (Duck); eleven presets; its graph shows how the sound dies
- Plugin Kit: convolution without latency, a graph for reverbs, and `ctx.offline` for exports
- Piano roll: drag the left edge of a note, Ctrl+drag to copy, Alt to leave the grid, Shift+S to split at the playhead, Shift+J to join, Shift+M to mute
- Piano roll: the names of the chords above the notes; with *Only notes of the scale*, chords go to the next chord of the scale when they are moved
- Velocity lane: Shift+drag draws a line, for a crescendo
- Score plugin: write and read music on staves, on sheets of paper. Rests, chords, two voices, ties, triplets, beams, accidentals, keys, drums and dynamics; one track, a piano or the full score; with the mouse, the letters or a MIDI keyboard
- Scores are saved as PDF, and as MusicXML for MuseScore, Sibelius, Finale or Dorico; MusicXML files open as tracks
- Plugins can add their own tabs, compiled or made of one QML file (example: `examples/plugins/PadGrid`)
- FLAC export (a plugin, on by default): exactly the quality of WAV, in about half the size, 16 or 24 bits
- Groups of tracks (right-click a track › Group, or Ctrl+G): they go through one bus with its own fader and effects, fold to one line in the Arrangement and the Mixer, and can be put in one another. Drag a track in or out of a group
- Write automation (Arrangement): what you do with the knobs, the faders and a MIDI controller while the song plays becomes automation, only where you touch them
- Pitch bend: a setting of every instrument track, to turn by hand, automate or move with an LFO; the pitch wheel of a keyboard bends the notes (from 1 semitone to an octave, Settings › MIDI), and its modulation wheel adds a vibrato
- Sequencer: a row can have its own length, from 1 step up (3 against 4, 12 against 16…). The section can be extended to where all the rows meet again
- Amp: a guitar and bass amplifier with its loudspeaker. Four amplifiers, four speakers, the place of the microphone, eight presets
- Graphs of the Filter (frequency and resonance in one point) and of the Multiband (bands and where they meet)
- Glass style (Settings › Appearance): rounder controls with a light on them, translucent menus and windows, in the spirit of macOS 26. Styles of your own can use it too, with `glass: true`
- Browser: loops are heard at the tempo and in the key of the project, on the beats of the song while it plays; filters for loops, single sounds and what goes with the key; “Find similar sounds”; as many folders as you want; volume of what is listened to
- History (Edit › History, Ctrl+Alt+Z): the list of what was done, to go back to any step and forth again
- Control tab (F4): eight macros that move several settings at once, each on its own range; LFOs on any knob or fader, in time with the song and the same at each export; knobs of MIDI controllers, learned with a right-click, that take hold without a jump
- LFOs drawn by hand: points, bends and steps on a grid; ready-made movements (pump, gates, stairs, swell…); around the value of the knob, only above it or only below it
- A dot on the knobs that something moves
- VST3 plugins: any of their settings can have a knob in the app, to be automated, or moved by an LFO, a macro or a MIDI controller. Turn it in the window of the plugin, then add it
- Halfstar Wave: a wavetable synth. Ten tables that change shape while they play, two oscillators with unison, filter and drive, and four movements driven by LFOs, an envelope, the velocity or chance; the waves are drawn, and dragged, above the knobs; sixteen presets
- Graphs in the effects of the Mixer: the curve of an EQ over the live spectrum, with points to drag; the curve of the Compressor, and how much it and the Limiter turn the sound down
- Parametric EQ: eight bands (bells, shelves, notches, cuts up to 48 dB per octave), on both sides, the middle or the sides
- Chain of effects: drag an effect to another place, copy it to another track, duplicate or reset it (right-click); A/B keeps two settings of an effect and goes from one to the other
- The sidechain of an effect is chosen in the list of tracks, by name
- Vocoder: a synth takes the words of a voice on another track
- Noise Gate: silence between the words and the hits, or a sound opened by the rhythm of another track
- Output of a track: Nowhere, for a track that is not heard and only drives the sidechain of others
- Plugins describe the graph of an effect in their descriptor, and any effect can ask for a sidechain
- Sampler: End, Loop (forward, back and forth), Loop start and Crossfade; the waveform zooms, has handles for the start, the end and the loop, and slices are moved, added and deleted by hand
- Sampler: Edit sound finds the note a sound plays and tunes the sampler to it, crops, removes silence and normalizes, always on a copy
- Audio clips: the tempo of a loop is heard, not guessed from its length, and can be corrected (Find, Half, Double) or given to the project; tune a clip to the key of the project, or the project to the clip; reverse, normalize
- Slice an audio clip to a new sampler track, with the notes that play it back
- Audio to Notes plugin: hum a melody or play a bass and get its notes, beatbox and get a kick, a snare and a hi-hat (Sound menu of audio clips)
- Plugins can add entries to the Sound menu of audio clips
- Missing sounds: a project looks for the ones that moved when it opens, and says which are nowhere; search for them in a folder (File › Find missing sounds)
- Drum pads: sixteen sounds on one track, with kits from every sound pack, settings and choke groups per pad; each pad has its row in the Sequencer, its name in the Piano roll, and grooves can fill them
- Shortcuts can be changed (Settings › Shortcuts), or taken from FL Studio, Ableton Live or Logic Pro; stop, record, loop, metronome and tap tempo can have one; menus and hints show the keys in use
- Effects: Doubler (copies of a voice, slightly late and out of tune) and Utility (volume, mono, swap, phase, rumble filter)
- Save a project as a template (File), and start new projects from it, under Yours
- Sessions plugin (off by default): several people on the same project, live. One computer starts a session, the others join with an invitation; everybody edits, hears and undoes their own changes, sounds are sent to those who miss them, messages, avatars in the status bar and on the tracks. Encrypted with a key made from the invitation
- Hints: hold the mouse on any button, knob, fader or tab to read what it does, in plain words, with its shortcut (Settings › General to turn them off)
- Settings: the options of every plugin have their page, and a plugin can be turned on or off there
- A click of the wheel closes tabs, windows and the Browser
- Plugin delay compensation: tracks stay together whatever the look-ahead of their effects, on every path of the mixer
- Recordings are placed where they were sung: the delay of the sound card is taken off, with a correction in Settings › Audio
- Faders, pan, mute, solo and sends slide to their new value, without clicks
- Automation: bend the way between two points with the handle in its middle, steps, exact values and removal of points with a right-click, value shown while dragging, points stick to the grid; lanes for the automation of the master
- Recording over a loop keeps every pass as a take; cut the clip and choose a take for each part
- Choice of the microphone in Settings › Audio
- Freeze a track (right-click its name): it plays a recording of itself and uses no processor; changing its notes, its effects or the tempo unfreezes it
- Time signatures: 3/4, 6/8, 12/8, 5/4, 7/8… next to the tempo; the grids, the metronome, the grooves, MIDI files and VST3 plugins follow
- Bounce a track or a clip to an audio track (right-click): the original is kept, muted
- Effect chains: thirteen ready-made ones for voices, drums, basses, pads and the master, your own, and copy and paste of effects between tracks
- Loudness (LUFS) and true peak: live on the master, and for each exported file
- Export: only the loop section, or a seamless loop with its tails folded over the beginning; level of the file (as mixed, −14 LUFS, −9 LUFS, −1 dB); dither for 16-bit files
- Chance per note, drawn again at each repeat: in the graph of the Sequencer, and in the lane under the Piano roll
- Effects: De-esser, Transient, Phaser (and flanger), Tremolo (and auto-pan), with presets

### Changed
- Welcome screen: every project and template shows a picture of its song, with its tracks, clips and notes; start from a template in one click, the ones you use come first; pin projects at the top, cards or list, search with Enter to open
- Recordings follow the tempo when it changes afterwards
- The Sampler keeps the highs of transposed sounds
- Launcher: the installed version opens at once if you want (Open now, Update later), and a slow or missing connection no longer keeps you waiting; the download shows its size
- New mascot: the icon, the launcher, the installer and the start-up screen, where it is alone on the desktop
- A duplicated track keeps its LFOs and macros
- Settings of effects and instruments take less room: knobs together, lists together
- Automation no longer changes the settings of the mixer: when the song stops, faders and knobs come back to where they were
- Slices → loop keeps the rhythm of a loop
- A voice or a pad dropped in the Arrangement is no longer stretched as if it were a loop

### Fixed
- The hint of a button no longer covers the menu it opens
- The time signature and Tap, in the title bar, are clicked again: they moved the window instead
- A song that is exported twice gives the same file: instruments and effects no longer remember what was played before, and an export never starts with the end of an earlier note
- An export made just after opening a project could miss notes of Halfstar Acoustic, whose recordings were still loading
- Delays, choruses and reverbs read their memory exactly, wherever they are in it
- Grooves and drum pads: sounds called “Open hi-hat” or “HiHat Open” were taken for closed hi-hats
- The window buttons left the screen in a narrow window: the menus now go behind one button, and what matters least in the title bar steps back
- VST3 plugins: the window of some of them (Dexed…) was empty when it was opened again
- VST3 plugins in mono heard nothing; plugins are told the place in the song in samples too
- VST3 plugins: the copy of a track, and a track or an effect that comes back with an undo, have the plugin as it was, not as it was at the last save
- When the song looped, notes held until its end could ring over the next pass, for ever at some tempos (120 BPM at 48 kHz)
- A note that swings ends on time
- Live: a clip launched without a grid could lose its first note
- A sound listened to in the Browser during an export was in the file, and the transport could cut the export
- The microphone works again after the audio settings are changed while recording is armed, and is closed when a take ends disarmed
- Saving no longer stops the song while the sounds are copied
- Deleting a group keeps its tracks in the group around it
- Renaming a project to the name of another one in the same folder opened that one; only changing capitals was refused on Windows; names that Windows does not accept are changed
- Duplicating a project that lies among other files copied all of them
- A damaged project, with notes or section names cut short, closed the application when it was opened
- Sessions: when one was closed, the others could take it for a lost connection and try to come back
- Restoring a version asks what to do with unsaved changes
- A sound card that is unplugged is replaced by the one that is there, and the song goes on; without any, the sound comes back when there is one. What was being recorded is kept
- Settings: no scroll bar over the list of pages
- Uninstalling left the program on the disk; it now removes all of it, and never the other files of the folder that was chosen
- Installer: a folder that holds other files gets a folder of its own for Halfstar Studio
- Launcher: closing it while an update is installed no longer opens the application
- Loops stretched to the tempo, and transposed audio, were heard 60 to 80 ms late: they are on the beat. Copies of loops that are no longer used leave the memory
- Frozen drum pads stay frozen when the project is saved for the first time
- Notes at a change of tempo are placed to the sample, and exported where they were heard
- Community: a plugin updated or removed while it was running could come back in its old version at the next start
- A MIDI file cut in the middle of its tempo is no longer read past its end
- Audio clips keep the attack of their sound: a short fade softened the first hit of drum loops
- Folding a group, or comparing the settings of an effect, no longer unfreezes a track
- After the sample rate was changed in the settings, instruments that were already loaded played out of tune
- OGG files, which the Browser shows, could not be played
- Frozen tracks and 32-bit WAV files louder than 0 dB were cut off: they keep their peaks
- A recording, an export or a frozen track that does not fit on the disk is reported, instead of leaving a damaged file
- Recordings begin and end without a click
- Delay: after a change of tempo, the echoes stopped a few samples away from their place
- MusicXML: a note tied over a bar line stays one note when it changes voice
- A bus could be dragged into a group that already went through it, so that the sound went round in circles
- Piano roll: two quick clicks no longer draw a sliding note, a click on a short note no longer makes it longer, and chords keep their shape at the ends of the keyboard
- Piano roll: notes pasted in another clip land at the same place as in the first one
- A square was visible behind the round corners of menus, lists and tooltips
- Loops stretched to the tempo of the project, or transposed, played 60 ms late and lost their end
- Sounds that are no longer used leave the memory
- Launcher: a damaged download is refused, and a computer that stops during an update keeps the previous version
- VST3 plugins: with many of them, knobs turned in their own window were not heard; such changes now also ask to be saved
- VST3 plugins: their window had the wrong size when Windows scales the display, and could be stretched when the plugin does not allow it
- VST3 plugins: a new latency, or another program chosen in the plugin, is taken into account
- Replacing a VST3 instrument by another one gave it the settings of the first
- Closing a tab could leave an empty page
- After a fade-out by automation, the song stayed silent when played again or exported
- Saving or undoing while the song plays no longer records the position of automated faders
- Muting an automation clip had no effect
- Piano roll: pressing a key with notes selected after an undo could crash; the selection is kept after an edit, so ↑ can be pressed several times; pasting twice no longer piles the notes up; quantizing a note at the end of a loop no longer silences it; tools no longer double the length of a clip for nothing
- A note could ring for ever: a click on a step of a synth row, or a key held while another track is selected or another window comes in front
- MIDI keyboards: the sustain pedal works; a note held while the loop starts again is recorded whole
- MIDI files: one track per instrument for songs stored in a single track; damaged files are refused without harm
- Sequencer: steps that were humanized or played are shown again
- Renaming, describing or deleting the project that is open could lose its sounds, or cut the project in two folders
- Deleting the first bars of a song section removed its name
- An export could miss a few milliseconds when the sound card asked for sound at the same moment
- Notes could fall one sample early, depending on how the sound card cuts the time
- The first echo of Delay was out of tune, and Filter started with a very short sweep
- A recording was not in the history, not marked as unsaved, and not shown until the next edit
- A microphone plugged in one side of a stereo sound card is no longer heard on one side only
- Waveforms of long recordings were blurred when zoomed in
- Sessions: two tracks given the same name at the same moment could be called differently on each computer
- The build of a release failed when the identifiers of an online service were given as the JSON file they come in
- Audio clips: some samples were played twice and others skipped, which slightly roughened the sound; clips are now read exactly
- Audio clips were cut for an instant, or went past the end, when the loop section started again
- Solo on a bus silenced everything; it now plays the tracks that go through it
- Exports and stems started a few milliseconds late when an effect looks ahead (Limiter, Pitch Correct)
- A full disk or a crash while saving can no longer damage a project
- Two different sounds with the same name and the same size could become one when the project was saved
- Switches and lists of instruments and effects did not follow undo and presets
- Long entries of the menus ran into their shortcut
- A sound cut before its end no longer clicks
- Another sound on a sampler starts at its beginning, whatever the start of the previous one

## [2026.0.3] — Beta — 2026-12-21

### Added
- Community: packs, plugins and free VST3s listed in the app (Tools › Community); one click to install a pack, checked against its fingerprint; anyone can add to the list with a pull request (docs/registry)
- SoundCloud and Google Drive plugins: send an export, or back up a whole project with its sounds, without leaving the app (off by default, in Tools › Plugins)
- Zoom in height in the Arrangement, the Piano roll and the Sequencer (Alt+wheel or the sliders), Fit, and a view that follows the playhead
- Arrangement: select several clips (box, Shift+click, Ctrl+A), move them together across tracks, copy, cut and paste, trim from the left, split at the playhead
- Clip settings under the Arrangement: name, colour, mute, transpose, gain, pitch, fades, tempo; fade handles on audio clips
- Arrangement: overview of the whole song, fader and level in each track header
- Sequencer: graph of the selected row (velocity, pitch, rolls) and row tools (fill, shift, reverse, humanize, accents, copy)
- Mixer: live spectrum of the selected track
- Import a MIDI song as tracks
- Plugins can declare options, menu entries and toolbar buttons
- Browser: the Plugins page has filters (instruments, effects and their families, favourites, installed), instruments as tiles and effects as a list with their colours; effects can be dragged onto any track, mixer strip or effect chain, or double-clicked
- Tracks can be dragged to another place in the Sequencer, the Arrangement and the Mixer; the sound does not change
- F2 renames the selected track; two tracks never share a name
- Piano roll: a ruler with the bars of the song, and Write repeats, to change each bar of a repeated pattern
- Up to 32 effects per track, in a chain that scrolls

### Changed
- The Piano roll edits the selected track on the section shown by the Sequencer, with the same section controls; drawing in empty bars creates the clip
- Piano roll: new look, with louder notes brighter and the root of the scale marked
- Arrangement: new look, darker timeline with bars in groups of four, clearer clips and headers, new track colours (older projects get them too)
- Buses can be anywhere in the track list
- Lists scroll with the wheel, the trackpad and the scroll bar, never by dragging their content
- SoundCloud, Google Drive and Songwriter are off until you turn them on in Tools › Plugins
- Ctrl+Q no longer quits: it quantizes in the Piano roll

### Fixed
- The editors were blurred, with uneven lines, when Windows scales the display (125 %, 150 %)
- Stop left high notes ringing; deleting, moving or muting a clip while it plays no longer leaves a note on
- Keys no longer reach the studio hidden behind the welcome screen
- Playing uses much less of the processor: the editors are no longer redrawn on every frame
- The options of the first effect of a track did not show until another one was added
- Double-clicking a clip in the Arrangement opens the Piano roll again
- Crusher no longer makes noise when nothing plays
- Effects with lists among their settings were cut off in the Mixer

## [2026.0.2] — Beta — 2026-12-21

### Added
- Browser: sounds sorted by style and role, search (Ctrl+F), favourites, arrow-key preview, and an Instruments page where every preset can be heard, dragged onto a track or added as a new one
- Ten genre packs with drums, loops and presets: Drill, Phonk, Boom Bap, Afro & Amapiano, House, Techno, Bass Music, Reggaeton & Latin, Synthwave, Jersey & Club — about 180 new sounds
- Instruments: Halfstar Acoustic (ten recorded instruments, CC0), Halfstar FM and Halfstar Macro (based on Plaits, MIT), and over 80 instrument presets by style
- Effects: Multiband, Pump, Gate, Time, Stereo, and Tape, Space, Console and Crusher (based on Airwindows, MIT); the effects menu is grouped by use
- Sequencer: drum grooves by style, solo, pan and volume on every row, steps that use the full width
- Piano roll: chords, basslines and melodies written in key by style, strum, chop and transform tools, ghost notes, Ctrl+X and Ctrl+Q
- Arrangement: named song sections, Duplicate section, insert and delete bars on every track
- Transport: Capture, tap tempo, one-bar count-in before recording, CPU meter
- Ten project templates by genre, with song sections
- Plugins: native plugins describe their own parameters, so a new instrument or effect needs no change in the app; plugins can carry presets and bundled files; each sound library has its own source
- `--selftest-plugins` plays every instrument, effect and preset; run by CI

### Changed
- Unison patches of Halfstar Synth use about ten times less CPU; instruments no longer slow down while their sound dies away
- Tooltips follow the theme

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

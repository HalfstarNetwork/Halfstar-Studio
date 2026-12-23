# Roadmap

What is being worked on in the `feat/pro-workflow` branch, chapter by chapter. A chapter is merged
into `main` when its self-tests pass. Ideas and priorities are open to discussion in the
[issues](https://github.com/HalfstarNetwork/Halfstar-Studio/issues).

Legend: `[x]` done, `[~]` in progress, `[ ]` planned.

## Already in the project (not to be done again)

Universal tracks, linked clips, sequencer with rolls and grooves, piano roll with chords, scales and
Songwriter, clip editing (fades, transpose, gain), song sections, buses and sends, 18 effects (22 with those of chapter 5) and
5 native instruments, presets, community registry, sharing, live Sessions, styles, hints.

## Chapter 1 — An engine you can trust

- [x] Audio clips are exact, to the sample, when the loop section wraps, and read sample by sample
- [x] Solo on a bus plays the tracks that go through it (it was silent)
- [x] Faders, pan, mute and sends move without clicks
- [x] Plugin delay compensation: tracks stay in time whatever their effects
- [x] Exports and stems start on time, without the delay of the plugins
- [x] Recordings are placed where they were sung, with a manual correction
- [x] Saving can never damage the project file, even with a full disk or a power cut
- [x] Sounds with the same name and size are not mixed up when a project is saved
- [x] `--selftest-engine`, run by CI

## Chapter 2 — Automation

- [x] Curves between points, steps, point removal, exact values, points on the grid
- [x] Read the value while dragging
- [x] Settings come back to rest when the song stops (a fade-out left the song silent)
- [x] Lanes for the master
- [x] `--selftest-editors`: mouse gestures, run by CI

## Chapter 3 — Finishing a song

- [x] Loudness (LUFS) and true peak, measured on export and live
- [x] Seamless loops: the tails are folded over the beginning
- [x] Export the loop section only, target loudness, dither

## Chapter 4 — Rhythm and variation

- [x] Chance per note, so that loops do not repeat exactly
- [x] Better sound of the sampler when notes are transposed

## Chapter 5 — More effects

- [x] De-esser, transient shaper, phaser / flanger, tremolo / auto-pan

## Chapter 6 — Recording

- [x] Choice of the microphone
- [x] Recording over a loop keeps every pass as a take, to pick the best one
- [x] Mono microphones on both sides, whatever the sound card
- [x] Waveforms of long recordings stay detailed when zoomed in

## Chapter 7 — A lighter, tidier project

- [x] Freeze a track: its instrument and effects are rendered, and use no processor
- [x] Save the chain of effects of a track, and load it on another

## Chapter 8 — Bug hunt

- [x] Every self-test with the memory and undefined behaviour sanitizers: nothing found
- [x] The stress test also freezes, bends automation, draws chances, changes takes and effect chains
- [x] Review of the piano roll, the sequencer, MIDI, projects and export: see the changelog
- [x] The thread sanitizer: nothing found
- [x] Review of the community packs and the launcher
- [x] Review of the Browser

## Chapter 9 — From notes to sound

- [x] Bounce a track or a clip to a new audio track
- [x] Time signatures other than 4/4

## Chapter 10 — Big songs

- [x] The tracks are shared between the cores of the processor, the sound stays the same
- [x] The sound does not wait for edits, saving and drawing, measured on 80 tracks and 150 000 notes
- [x] The song goes on while something is loaded
- [x] Loops prepared on all the cores, a window that draws two to three times faster

## Chapter 11 — What is heard is what is exported

- [x] Random songs are compared to the last bit: exported twice, on one core or several, saved and opened, frozen
- [x] Every instrument and effect with its settings anywhere: an export is always the same file
- [x] Instruments that play the same whatever the sound card asks for
- [x] Automation, LFOs and written gestures in time with the sound, when a plugin needs time
- [x] A compressor driven by a track whose plugins need time waits for it: it ducked a little late
- [x] The random songs also use takes, parts of a sound, tunings, layers, mixes and the outputs of plugins
- [x] And the tools that write music: key change, transitions, feel, variations, chops
- [x] Undone and done again over sixty steps, alone or in a session: the same song
- [x] Three people who edit at random at the same time, with everything that refers to something else: routes, layers, outputs, mixes
- [x] Tracks exported separately add up to the mix, to the sample
- [x] Songs at random written and read again as MIDI, .als, .flp and MusicXML: the same notes
- [x] MIDI songs with their drums on pads and instruments that resemble those of the file
- [x] A hand that clicks, drags and types anywhere in the editors, while the song changes under it

## Chapter 12 — Everything at hand in a small window

- [x] Every screen, instrument, effect and tool looked at in the smallest window, light and dark: nothing cut off, names that can be read
- [x] Toolbars and tabs that scroll, and always show what is in use
- [x] Lists that work with the keyboard alone, and the space bar that only plays
- [x] A clip that is moved goes over the others, and a quick mouse draws every value
- [x] What has just been made is shown: the notes of a voice, a new LFO, a macro
- [x] A command palette that finds commands by their words, and by the names they have elsewhere
- [x] The first minutes of a beginner, followed from the first page to the export
- [x] A recording that is drawn as it is sung, and a microphone that is muted that is told
- [ ] Tried with a real sound card, a microphone, and plugins from well-known makers

## Later

- [x] FLAC export (`feat/modulation`)
- [x] Tempo changes (`feat/modulation`)
- [x] Time signatures other than 4/4 (`feat/modulation`)
- [x] Track groups that fold (`feat/modulation`)

# Sampling and beatmaking — the `feat/sampling` branch

## Chapter 1 — The sampler of a beatmaker

- [x] The tempo and the key of a sound are heard in the sound itself, not only read in its name
- [x] Sampler: End, Loop (forward, back and forth), Loop start, Crossfade
- [x] Waveform: zoom, handles for the start, the end and the loop, slices moved, added and deleted by hand
- [x] Find the root note of a sound
- [x] Edit a sound: crop, normalize, remove silence; the original file is never changed
- [x] Audio clips: tempo of the loop shown and corrected (detect, half, double), reverse, key of the project
- [x] Slice an audio clip to a new sampler track, with the notes that play it back
- [x] `--selftest-sampling`, run by CI

## Chapter 2 — From audio to notes

- [x] Plugin: writes the notes of a voice, a bass or a melody that was recorded
- [x] Beatbox and drum loops become a kick, a snare and a hi-hat
- [x] Plugins can add entries to the Sound menu of audio clips

## Chapter 3 — Projects you can count on

- [x] Find the sounds that a project is missing, wherever they went
- [x] Save a project as a template

## Chapter 4 — Mixing helpers

- [x] Doubler: a voice sung several times
- [x] Utility: volume, mono, swap, phase, rumble filter

## Chapter 5 — At home for people who come from another studio

- [x] Shortcuts that can be changed, with the keys of FL Studio, Ableton Live and Logic Pro
- [x] Keys for stop, record, loop, metronome and tap tempo

## Chapter 6 — Drum pads

- [x] Sixteen sounds on one track: volume, pan, pitch, decay, filter, start, reverse and choke group of each
- [x] Kits made from the sound packs, in the order of General MIDI (pad controllers, drum files)
- [x] One row per pad in the Sequencer; the Piano roll names the keys after their sounds
- [x] Grooves fill the pads of the selected track

## Chapter 7 — Finding the right sound

- [x] The Browser plays loops at the tempo and in the key of the project, on the beats of the song
- [x] Filters: loops, single sounds, in the key of the project
- [x] Find the sounds that sound like another one
- [x] As many folders as wanted; their sounds are listened to once, in the background
- [x] Stretched loops keep their hits on the beat, to the millisecond

## Later

- [x] Granular instrument (`feat/sound-engines`)

# Mixing tools and sound design — the `feat/mixing-tools` branch

## Chapter 1 — See what you mix

- [x] EQ: its curve over the live spectrum, with points to drag
- [x] Parametric EQ plugin: eight bands, steep cuts, mid and side
- [x] Compressor and Limiter: curve, gain reduction as it happens
- [x] Sidechain chosen by the name of the track, not by its number
- [x] Any plugin can have a graph: it is described in its `.hsplugin`

## Chapter 2 — One track plays with another

- [x] Sidechain for every plugin that asks for one, not only the Compressor
- [x] Vocoder, driven by a voice on another track
- [x] Noise gate, with a sidechain to key it
- [x] Tracks that are not heard and only drive the others (ghost kick)

## Chapter 3 — Halfstar Wave

- [x] Wavetable synth: tables that move, two oscillators, modulation
- [x] Its waves are drawn above the knobs: any instrument can draw its own

## Chapter 4 — The launcher

- [x] Open the installed version without waiting, put an update off
- [x] Damaged downloads are refused; an update that is interrupted keeps the previous version
- [x] The launcher updates itself too

## Chapter 5 — Chains of effects

- [x] Effects are dragged to another place in the chain
- [x] Copy an effect to another track, reset it, compare two settings (A/B)

## Chapter 6 — Guitars and filters

- [x] Amp: guitar and bass amplifiers with their loudspeakers
- [x] Graphs of the Filter and the Multiband

## Chapter 7 — Rows that turn

- [x] Rows of the Sequencer with their own length (polymeter)
- [x] Extend the section to where the rows meet

## Chapter 8 — Written music

- [x] Plugins add their own tabs: compiled, or one QML file
- [x] Score: staves on paper, written with the mouse, the letters or a MIDI keyboard
- [x] PDF and MusicXML, both ways
- [x] Articulations, chords, sections, slides; names of the notes to learn to read
- [x] Slurs: chapter 15
- [x] Time signatures (`feat/modulation`)

## Chapter 9 — Rooms

- [x] Convolution in the Plugin Kit, without latency
- [x] Rooms: thirteen places computed from their size and their walls, with a graph
- [x] Impulse responses of your own, in Rooms and in the Amp

## Chapter 10 — Clean recordings

- [x] Work on the spectrum in the Plugin Kit, for the two below
- [x] Denoise: the hiss, the fan and the hum of a room go away, the voice stays
- [x] Smooth: harsh resonances of a voice, a cymbal or a synth are lowered while they ring

## Chapter 11 — In tune, and only when needed

- [x] Tuner: the note and how far it is, for a guitar, a bass, an 808 or a voice
- [x] Dynamic EQ: bands that only move when their frequencies get loud, or when another track plays

## Chapter 12 — Echoes and clouds

- [x] Echo: a tape, an analog and a clean delay; a time for each side, echoes that melt into a cloud, that step back under a voice, or that are held
- [x] Shimmer: a reverb whose tail climbs, an octave or a fifth at a time

## Chapter 13 — Another voice

- [x] Singer: how high it sings and how big its mouth is, one without the other, live; two more voices, a robot, a whisper
- [x] Resonator: any sound played on tuned strings and tubes, in the key of the song

## Chapter 14 — Weight and movement

- [x] Rotary: the turning speaker of an organ, that takes its time to speed up and to slow down
- [x] Shifter: every frequency moved by as many hertz, up, down or both at once; from a slow swirl to a bell
- [x] Drum Bus: weight, bite and glue for all of the drums, with a low note tuned to the kick
- [x] Rider: a hand on the fader of a voice, that keeps it above the music

## Chapter 15 — Music that breathes

- [x] Slurs in the Score, that are heard: notes tied into one breath; in MusicXML both ways
- [x] Music that swells and fades, written with its hairpins
- [x] Parts for a clarinet, a saxophone or a horn, written in their own key

## Chapter 16 — Keyboards of the stage

- [x] Organ: drawbars, wheels, percussion, key click; made for the Rotary
- [x] Keys: electric pianos with tines, reeds and strings, heard by their pickups

## Chapter 17 — Better, or only louder?

- [x] An effect at the same loudness as without it: a button on each effect, so that what is louder does not win
- [x] The whole chain of a track against the bare sound, at the same loudness

## Chapter 18 — Room for every track

- [x] Where two tracks cover each other: seen on the spectrum of the mixer, against the track you choose
- [x] Make room, in one click: the other track steps back there, only while this one plays

## Chapter 19 — A mix to start from

- [x] Rough mix: every track is listened to, and its fader goes where a track like it usually is; undone in one click

## Chapter 20 — What is wrong with my mix?

- [x] Check the mix: clipping, low notes that are not in the middle, a voice under the music, rumble, tracks nobody hears; in plain words, each with its repair

## Chapter 21 — Seen as well as heard

- [x] What an effect does, measured on the effect itself and drawn above its knobs, for any plugin that asks for it
- [x] The wave before and after: saturation, clipper, crusher, tape, console, amplifier
- [x] Echoes and tails over the beats, left and right: delays, reverbs, doubler
- [x] The volume over the beats: pump, gate, tremolo

## Chapter 22 — A little of it, and only there

- [x] The amount of any effect, VST included: from the bare sound to the effect alone, in time whatever its delay; automation, LFO and macros
- [x] The part of the sound it works on: all of it, the middle, the sides, the low or the high notes

## Chapter 23 — Ready to be heard by others

- [x] Finish the song: the whole song is listened to, and the master gets an EQ and a limiter set for where it goes, streaming or a club; what was done is said in plain words, and can be changed or undone
- [x] The tone of a song you like, given to yours: as much of it as you want

## Chapter 24 — Six strings

- [x] Halfstar Guitar: electric, steel, nylon and bass guitars whose strings really vibrate; the pick, the place where it hits, the pickup, the palm of the hand
- [x] Played like a guitar: chords that are strummed up and down, hammered and sliding notes, two guitars left and right
- [x] Presets and chains with the Amp: clean, crunch, funk, metal, slap, soft ballads

## Chapter 25 — Under the hand

- [x] Mouse pointers of our own, one for each thing that the mouse can do
- [x] As fast as the screen: every image of a 100, 144 or 240 Hz screen is used, and the playhead glides

## Chapter 26 — Smooth, even with a big song

- [x] The Arrangement and the Sequencer drawn two to three times faster, with a hundred tracks and thousands of clips; the tests measure it

## Chapter 27 — Someone who plays the guitar

- [x] Guitarist, a note effect: hold a chord, and it is played as a guitar would, with the fingers where a hand can put them, in the rhythm of a style
- [x] Strokes down and up, muted ones, bass then chord, fingers one after the other

## Later


# Instruments made of sounds — the `feat/sound-engines` branch

## Chapter 1 — Sounds that are kept whole

- [x] Frozen tracks and 32-bit files above 0 dB, full disks, clicks of recordings, echoes after a change of tempo

## Chapter 2 — SoundFonts

- [x] An instrument that plays SoundFont (.sf2) and SFZ files: thousands of free instruments
- [x] Choose the preset by name; key and velocity zones, loops, envelopes, filter
- [x] Drop a file on a track, find them in the Browser; projects keep them
- [x] Self-tests, damaged files included, in `--selftest-sampling`

## Chapter 3 — Granular

- [x] An instrument that plays a sound as a cloud of grains: position, size, density, spray, pitch
- [x] Any instrument plugin can be given a sound

## Chapter 4 — Drums made from scratch (`feat/sound-tools`)

- [x] Halfstar Drum: a synth for one drum at a time. Kick, snare, clap, hi-hats, cymbal, tom, rim, cowbell, shaker, each with the same few knobs
- [x] Presets by style; the drum is drawn above its knobs
- [x] An open hi-hat stops when it is hit again; a kick is played in key

## Chapter 5 — Instruments of your own (`feat/sound-tools`)

- [x] Sample an instrument: any synth or plugin becomes a light SFZ instrument, with its velocities, its loops and its releases
- [x] Make an instrument from recordings of notes: their pitch is heard, they are spread on the keyboard

## Chapter 6 — A Browser that knows your sounds (`feat/sound-tools`)

- [x] Your own instruments in *Browser › Instruments*, heard with a click like the others; SoundFonts are heard too
- [x] The folders and the recordings of the computer are searched with the sound packs, and new files appear by themselves
- [x] Favourites that come from any folder can be searched

## Chapter 7 — Throws (`feat/sound-tools`)

- [x] The sends are settings like the others: automation, LFOs, macros and controllers, written while the song plays. One word of a voice goes to the echo

## Chapter 8 — Feel (`feat/sound-tools`)

- [x] Timing of each step in the graph of the Sequencer: early, late, humanized, for a whole row

# Movement and control — the `feat/modulation` branch

## Chapter 1 — Everything moves

- [x] Eight macros: one knob moves several settings, each on its own range
- [x] LFO on any setting: shapes, in time with the song, the same at each export
- [x] MIDI learn: a knob of a controller moves a setting, without a jump when it is touched
- [x] Control tab, where all of these are seen and changed; right-click on any knob or fader
- [x] `--selftest-modulation`, run by CI

## Chapter 2 — Plugins from elsewhere

- [x] The settings of VST3 plugins can be automated, moved by an LFO, a macro or a controller
- [x] Move a knob in the window of a plugin to choose it
- [x] Knobs turned in the window of a plugin are heard, whatever the plugin

## Chapter 3 — Draw the movement

- [x] LFO drawn by hand: points, bends and steps, on a grid
- [x] Ready-made movements: pump, gates, stairs, swell
- [x] An LFO that only goes up, or only down, from the value of the knob

## Chapter 4 — Go back in time

- [x] History: the list of what was done, to go back to any step

## Chapter 5 — A face for Halfstar Studio

- [x] The mascot: icon, start-up screen, launcher, installer, documentation
- [x] Glass style, in the spirit of macOS 26
- [x] Analog style: buttons in relief, engraved signs, machines that look like machines
- [x] Thin icons for instruments and effects, one for each

## Chapter 6 — Hands on the song

- [x] Pitch wheel, on every instrument; pitch bend of a track, to draw, automate or move with an LFO
- [x] Modulation wheel: vibrato, or whatever it is linked to
- [x] Write automation by moving the knobs while the song plays

## Chapter 7 — Groups of tracks

- [x] Group tracks: they go through one bus, to mix and treat them together
- [x] Fold a group: its tracks are hidden in the Arrangement and the Mixer, and still heard
- [x] A track that is dragged into a group joins it

## Chapter 8 — Faster in the Piano roll

- [x] Both edges of a note, copies with Ctrl, off the grid with Alt
- [x] Split at the playhead, join, mute notes
- [x] Chords that stay in the scale when they move; their names above the notes
- [x] A line in the velocity lane, for a crescendo

## Chapter 9 — Songs that are not in 4/4

- [x] Time signature of the song: bars, beats, metronome, count-in, section, grid of every editor, Score, plugins
- [x] Grooves, generators and Songwriter fit its bars
- [x] Changes of tempo, at once or little by little: notes, voices, loops, automation, metronome, plugins, exports
- [x] MIDI files bring theirs; the whole song goes out as MIDI

## Chapter 10 — Compare with a record

- [x] Reference song: heard in place of the mix with one click, as loud as it, never exported
- [x] Loudness and tone of both, side by side

## Chapter 11 — Play live

- [x] Live tab (a plugin): the clips of the song in a grid, launched by hand in time; whole scenes; sounds and notes repeat
- [x] What was played is kept in the Arrangement
- [x] Launch clips and scenes from a MIDI pad controller

## Chapter 12 — Recordings in time

- [x] Tighten the timing of a recording: its hits, notes or syllables go to the grid, all the way or halfway
- [x] Moments of a sound that are moved by hand, the sound is stretched between them

## Chapter 13 — A voice, note by note

- [x] The notes that are sung are found in a recording and shown on a keyboard
- [x] Each one is moved to another key, brought closer to its pitch, or made steadier; the voice keeps its character

## Chapter 14 — Hear yourself

- [x] Monitoring: the microphone goes through the effects of its track, live
- [x] Input level before and while recording, a warning when it is too loud

## Chapter 15 — Record a band

- [x] Several tracks recorded at once, each from its own input of the sound card, alone or in stereo
- [x] Every input of the sound card is used as it is (from the third one they were mixed together)

## Chapter 16 — The same song, the same file

- [x] The same song always gives the same export

## Chapter 19 — Voices together

- [x] A double or a choir follows the timing of the main voice, word by word

## Chapter 18 — Plugins at home

- [x] The editor of VST instruments in the Instrument window, or in its own
- [x] As large as the window allows, never stretched

## Chapter 28 — Playing by hand

- [x] The letters an octave higher or lower; only the notes of the scale; the touch of a MIDI keyboard
- [x] Capture follows the timing chosen for recording

## Chapter 27 — What you play is written

- [x] Record on an instrument, whatever it is played with; each pass over a loop is a step of its own for Undo
- [x] Tidied up to a grid, triplets too, halfway, or as it was played; without the delay of the sound card
- [x] Only the loop section again, for notes too
- [ ] Tried with a real keyboard and a real sound card

## Chapter 26 — Several tracks at once

- [x] Picked with Ctrl or Shift in the three views; faders, pans, mutes and solos that move together
- [x] Moved, grouped, coloured, frozen, copied and deleted together

## Chapter 25 — The best of every take

- [x] The takes of a recording one above the other: drag across the best of each one
- [x] A take on a track of its own, to double a voice
- [x] What is sung again at the same place is a take too, with or without the loop

## Chapter 24 — Around a big song

- [x] From part to part, loop and zoom on the selection, gaps closed, one track alone in solo

## Chapter 23 — Plugins that misbehave

- [x] Installed plugins looked at by another process, in the background, and remembered
- [x] A song opens even when one of its plugins freezes or crashes the application

## Chapter 22 — Hands on the clips

- [x] A clip stretched by its edge, its sound, its notes or its automation
- [x] What is inside a clip moved, the clip staying where it is

## Chapter 21 — Played freely

- [x] The song follows a recording made without a metronome: its beats are found, and the tempo goes with them, bar after bar
- [ ] The beat of music that has none on the surface (long notes, a voice alone)

## Chapter 20 — For every hand, and every eye

- [x] Buttons, knobs and faders with the keyboard alone
- [x] Hits, clips and notes too, in the Sequencer, the Arrangement and the Piano roll
- [x] Names, values and messages for screen readers
- [ ] Tried by someone who uses a screen reader every day

## Chapter 17 — Songs from other studios

Two plugins, turned off by default. Made by looking at files and at public documentation of the
formats; no code, sound or preset of other software.

- [x] FL Studio projects (.flp): import and export
- [x] Ableton Live sets (.als): import and export
- [x] What could not be taken over is always said
- [ ] Exported files opened in FL Studio and in Live themselves; automation of FL Studio

# Words and songwriting — the `feat/lyrics` branch

## Chapter 1 — The words of the song

- [x] Lyrics are a part of the project: history, sessions, bars inserted, removed and duplicated
- [x] Lyrics tab (a plugin): one text, with headings such as [Chorus]
- [x] Syllables and rhymes of each line, by sound, in English and in French
- [x] Lines timed with one key while the song plays, or placed on the sections of the Arrangement
- [x] Prompter to sing them; text, LRC and SRT files
- [x] `--selftest-lyrics`, run by CI

## Chapter 2 — Finding words

- [x] Rhyme finder: words that rhyme with the line before while the next one is written, or with the word of the cursor; the most common first, by number of syllables, in English and in French
- [x] Words that nearly rhyme

## Chapter 3 — Words and melody

- [x] The lines of the song under the bars of the Arrangement: heard with a click, moved with the mouse
- [x] Title, artist, tempo, key and lyrics written in the exported files (MP3, FLAC, WAV)
- [x] Words under the notes in the Score, one syllable for each note, and in MusicXML

## Chapter 4 — A sheet to play from

- [x] The chords of the song over the words, found in what its tracks play, at the syllable where they change
- [x] Print the words (PDF), with or without their chords; a capo for guitarists
- [x] ChordPro files, for the applications of musicians

# Halfstar account — the `feat/halfstar-account` branch

- [x] Sign in to Halfstar in the browser, from the title bar or the welcome screen (core, optional)
- [x] The name and the picture of the account; kept without internet, forgotten when signing out
- [x] Checked in `--selftest-online`, with a stand-in for the site
- [x] Tried with a real account
- [x] Google Drive and SoundCloud: one button and the browser, nothing to set up
- [ ] Halfstar Studio registered with Google and SoundCloud (by its publisher, see Plugins/README.md)
- [ ] What the account is for, later: to be decided

# Chords of a song — the `feat/lyrics` branch

- [x] Chords tab (a plugin): the chords of the section, one card for each, read from the notes of the track
- [x] The chords of the key and those that surprise, with the ones that follow well; a click hears and writes them
- [x] Voicings that move as little as possible from one chord to the next, rhythms, bass note
- [x] Ready-made progressions by mood
- [x] `--selftest-chords`, run by CI


# VST2 plugins — the `feat/vst2` branch

- [x] Instruments and effects in the older format, through a free description of its interface (Steinberg's SDK cannot be given away any more)
- [x] The same as VST3 ones: list, window, automation, latency, sidechain, settings in the project
- [x] Files with many plugins inside (shells); 32-bit files say why they cannot be used
- [x] A plugin that crashes while it is looked at is left out next time; others are only opened once
- [x] `--selftest-vst2`, run by CI with two small plugins made for it; `--selftest-vst2 <plugin>` tries any other
- [x] The sounds that a plugin came with (its programs, VST3 too) are chosen in the app, above its knobs
- [x] The other outputs of drum machines on tracks of their own (VST3 too), tried with a VST3 instrument made for the tests
- [x] The notes that a plugin plays (its arpeggiator, its patterns) written in a clip, for any instrument

# Bug hunt — the `fix/bug-hunt` branch

Every bug gets a check in `--selftest-bugs` when it can be measured.

## Chapter 1 — Found by reading and by listening

- [x] Notes at the end of the loop, notes that swing, clips launched at once
- [x] Exports that nothing disturbs; the microphone after a change of settings
- [x] VST3 plugins: windows that open again, mono, their settings after an undo or in a copy
- [x] Projects: renaming, duplicating, damaged files, saving while the song plays
- [x] A title bar that fits in a narrow window

## Chapter 2 — The welcome screen (`feat/welcome`)

- [x] Pictures of the songs on projects and templates
- [x] Templates on the first page, the last ones used first; projects pinned at the top; cards or list
- [x] Listen to a template before choosing it (`feat/modulation`)
- [x] Guided tour: a first song in six things to do, that notices when they are done (`feat/modulation`)

## Chapter 3 — Damaged files, and a lighter application

- [x] `--selftest-damage`: thousands of projects, FL Studio, Live, MIDI and MusicXML files, sounds and archives damaged at random, also with the memory sanitizers
- [x] Nothing is drawn while nothing moves: the window was drawn again 48 times a second
- [x] Limiter, Compressor, Synth, 808 and Acoustic: the same sound for about half of the processor
- [x] The clock of the interface slows down while the window is reduced

## Next

- [x] Installer and launcher: uninstalling completely, never more than what was installed
- [x] A full disk: what was there stays, whole, and the user is told (`saveFile()` in `src/core/SaveFile.h`)
- [x] The sound card that is unplugged
- [x] The thread sanitizer, on the stress test, the sampler and the bugs: nothing found
- [x] Review of the Arrangement, the Sequencer and the Mixer

# Notes that play themselves — the `feat/note-effects` branch

## Chapter 1 — Note effects

Effects that change the notes before the instrument hears them, while the song plays. The notes of
the clip stay as they were written.

- [x] A chain of note effects on every instrument track, saved with the project, undone, shared in sessions
- [x] Any plugin can add one; their settings are automated and moved by LFOs, macros and controllers like the others
- [x] Arpeggiator, Chord, Strum, Scale, Note echo, Velocity, Humanize, Key range
- [x] Heard while playing a keyboard, in exports, in frozen tracks and in the Live tab
- [x] Write what they play into the clip
- [x] `--selftest-notefx`, run by CI

## Chapter 2 — Meters

- [x] Meters tab (a plugin): what a track or the master looks like, next to the other tabs
- [x] Stereo image and correlation: is it wide, does it survive in mono
- [x] Oscilloscope that stays in time with the song, to see a kick and its 808
- [x] Spectrogram: what happened in the last seconds, from bass to treble

## Chapter 3 — Recording in the middle of a song

- [x] Punch in and out: only a part of the song is recorded again; what is sung around it is kept

## Chapter 4 — Layers

- [x] A track can play the notes of another one: two instruments on one melody, each with its mix and its note effects
- [x] *Layer* in the instrument tab and in the menu of a track; splits of the keyboard with Key range
- [x] Heard live, in exports, in the Live tab, and when the first track is frozen; FL Studio and Live projects get the notes

## Chapter 5 — Mixes to compare

- [x] Keep the mix of a song under a name, go back to it, hear one then the other while the song plays

## Chapter 6 — Tracks to keep

- [x] Save a track with its instrument, its effects and its note effects, and add it to any project

## Chapter 7 — Recordings cut and joined

- [x] A recording that is cut in two sounds as if it was not: no hole at the cut
- [x] Remove the silences of a recording: one clip per phrase
- [x] Crossfade clips that touch or overlap
- [x] Join clips into one: recordings, and notes

## Chapter 8 — Expression

- [x] Pressure of the keys (aftertouch) on macros and settings, and given to VST2 and VST3 plugins

## Chapter 9 — Machines around the studio

- [x] MIDI clock: drum machines and synths start, stop and keep time with the song
- [ ] Tried with a real machine
- [ ] Following the clock of a machine

## Chapter 10 — The volume of a recording

- [x] A volume line drawn on an audio clip: a word up, a breath down, before the effects of the track

# From a loop to a song — the `feat/song-builder` branch

## Chapter 1 — Eight bars are not a song yet

- [x] Build a song (a plugin): the loop section becomes a whole arrangement, with an intro, verses, choruses and an ending; each track comes in when a track like it usually does
- [x] Several forms, by style and by length; what each track does can be changed on a grid before it is written; one step to undo
- [x] Breaths before a chorus: the drums stop for a beat, or the last bar is left to the melody
- [x] Or a drum fill, on a snare or on drum pads
- [x] `--selftest-song`, run by CI

## Chapter 2 — A sound taken apart

- [x] Split a sound (a plugin): the drums of a sample on one track, its notes on another, its bass alone
- [x] The middle and the sides of a stereo record, for the voice or for what is around it

## Chapter 3 — The feel of a record

- [x] The timing and the accents of a recording, or of a clip, given to the notes of other tracks, all the way or halfway
- [x] Swings and feels that come with it, and those that you keep

## Chapter 4 — Rhythms

- [x] Hits spread evenly (Euclidean rhythms) and fills at the end of a row, in the Sequencer

## Chapter 5 — Into the next part

- [x] Transitions (a plugin): rising noises and tones, falls and impacts, made to the length, the tempo and the key of the song; before one chorus, or all of them
- [x] The reversed echo of a track, that leads to what it plays next

## Chapter 6 — Other tunings

- [x] The tuning of the song: the maqams and their quarter tones, just and old temperaments, an A of 432 Hz; heard on every instrument, VST3 ones that can too
- [x] Scala files (.scl), with any number of notes in an octave

## Chapter 7 — The second time is not the first

- [x] Variations (a plugin): a few notes of the bars that are chosen change, what is strong stays; as little or as much as wanted, heard while it is chosen

## Chapter 8 — From a tune to its chords

- [x] Chords that hold a melody, written or sung, in the Chords tab; asked again, other ones
- [x] A second voice in the scale: thirds, fourths and sixths

## Chapter 9 — A key that suits the voice

- [x] Change the key (a plugin): the whole song higher, lower or in another scale, with its recordings and the effects that hold a key; drums stay
- [x] Only some bars: a last chorus a tone higher

## Chapter 10 — Ideas that are not lost

- [x] My ideas (a plugin): the loop section kept with its tracks, and brought into any other song, in its key and at its tempo

## Chapter 11 — A voice that is an instrument

- [x] Vocal chops (a plugin): the syllables of a voice that hold a note, one of them tuned on a sampler, and a melody it sings over the chords of the song
- [x] Backing vocals (a plugin): the singer again, a third higher, a sixth lower, an octave away or as a double, with the chords of the song
- [ ] Both tried with many real voices

## Chapter 12 — The form of a song you like

- [x] Build a song like a finished one: its parts are heard, with their length and what plays in them, in a song made on a computer or played by hand
- [ ] Tried with many released songs

## Chapter 13 — Movements that lead somewhere

- [x] Transitions that move a track or the whole song: filter, bass, fades, echo, reverb, turntable, back in place on the first beat of the next part

# The craft of a beat — the `feat/beat-craft` branch

## Chapter 1 — Loud, and still clean

- [x] Clipper: the peaks of drums and 808s cut without the harshness of a digital overload; from a hard edge to a soft one, seen as it happens

## Chapter 2 — A track a hair early

- [x] Delay of a track: a few milliseconds early or late, for a snare that drags or a bass that waits for the kick
- [x] Sends taken before the fader: the reverb of a sound that is not heard itself

## Chapter 3 — Loops that do not repeat

- [x] Notes that wait for their turn: one time out of two, the last of four, only the first time

## Chapter 4 — Broken on purpose

- [x] Beat repeat: pieces of the beat caught and played again, on the grid, by chance or by hand
- [x] Vinyl: the dust, the wear and the unsteady motor of an old record

## Chapter 5 — Each note its own

- [x] Pan and tuning of a note, on top of those of its track: in the Sequencer and the Piano roll, with every instrument that can

## Chapter 6 — A click to play with

- [x] Metronome: three sounds, a volume, clicks between the beats, only while recording, one or two bars counted before

## Chapter 7 — Synths that are not in the computer

- [x] A track plays a synth or a drum machine: its port and its channel, in time with the speakers; no note stays when the song stops, or when the machine is changed or unplugged
- [ ] Tried with a real machine
- [ ] Its sound brought back by itself on an audio track

## Chapter 8 — The studio records itself

- [x] A track, the song or what leaves the master, recorded live on an audio track with every knob that is turned, exactly as it was heard
- [x] Metronome over the song, no longer in it

## Chapter 9 — A kit under the hands of a drummer

- [x] A pad on a track of its own, with its fader and its effects
- [x] Several sounds on a pad: in turn, by chance, by strength or together
- [x] Mute and solo of each pad, in the Sequencer

## Chapter 10 — Your own drums

- [x] Kits of your own, kept with their sounds for every song
- [x] A kit made from a folder of drums, told by their names or by the folders they are in; other ones by chance
- [x] The next sound of its kind on a pad, with an arrow
- [x] The drums of a kit in tune with the song

## Chapter 11 — A beat to send

- [x] A second copy with the voice tag of the producer, the clean one untouched
- [x] Tempo and key in the name of the file

## Chapter 12 — Rolls under a finger

- [x] A pad or a key that is held plays again and again, on the grid of the song, and is recorded there
- [x] The strength of each hit from the pressure of the finger, on pads that feel it
- [ ] Tried with real pads

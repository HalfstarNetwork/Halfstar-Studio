#pragma once
// In-house vector icons, drawn on the fly in the current theme colors.
#include <QIcon>
#include <QImage>
#include <QString>

namespace halfstar::Icons {

enum class Id {
    Play, Stop, Record, Metronome, Pencil, Scissors, Eraser, Plus, Minus, Loop,
    ZoomIn, ZoomOut, Up, Down, Trash, Copy, Folder, Plugin, Pattern, Song, Mute, Solo, Wave,
    Gear, Search, Home, Star, Dice, Chord, Midi, Save, Clock,
    Left, Right, WinMinimize, WinMaximize, WinRestore, WinClose, Link, Piano, Mixer, Grid, Capture, Select, ZoomX, ZoomY, Fit, Follow, Cloud, Community, People, Person,
    // Plugins (PluginIcons.cpp)
    Eq, Filter, Tune, Stereo, Compress, Limit, Bands, Drive, Crush, Tape, Console, Reverb, Delay, Chorus, Gate, Pump, Speed, Halo, DeEss, Transient, Phaser, Tremolo,
    Bass, Bell, Strings, Macro, Saw, Score, Lyrics,
    Headphones, Mic, Crossfade,
    Repeat, Vinyl,
    Amp, Vocoder, Clip, Ride, Drum, Echo, Shimmer, Double, Shift, Room,
    Rotor, Fork, Trim, Denoise, DynEq, ParEq, Smooth, Needle, Drawbars, Grains,
    Takes
};

// Two-state icon (normal / active) matching the current theme
QIcon get(Id id);
// The icon in one colour, px pixels square (Qt Quick image provider)
// fine: thin lines and nothing else, whatever the style (plugins in lists)
QImage render(Id id, const QColor& color, int px, bool fine = false);
// "play" -> Id::Play; false when unknown
bool fromName(const QString& name, Id* id);

} // namespace halfstar::Icons

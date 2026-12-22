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
    Repeat, Vinyl
};

// Two-state icon (normal / active) matching the current theme
QIcon get(Id id);
// The icon in one colour, px pixels square (Qt Quick image provider)
QImage render(Id id, const QColor& color, int px);
// "play" -> Id::Play; false when unknown
bool fromName(const QString& name, Id* id);

} // namespace halfstar::Icons

#pragma once
// In-house vector icons, drawn on the fly in the current theme colors.
#include <QIcon>
#include <QString>

namespace halfstar::Icons {

enum class Id {
    Play, Stop, Record, Metronome, Pencil, Scissors, Eraser, Plus, Minus, Loop,
    ZoomIn, ZoomOut, Up, Down, Trash, Copy, Folder, Plugin, Pattern, Song, Mute, Solo, Wave,
    Gear, Search, Home, Star, Dice, Chord, Midi, Save, Clock,
    Left, Right, WinMinimize, WinMaximize, WinRestore, WinClose, Link, Piano, Mixer, Grid
};

// Two-state icon (normal / active) matching the current theme
QIcon get(Id id);

} // namespace halfstar::Icons

#pragma once
// Icônes vectorielles maison, dessinées à la volée dans la couleur du thème.
#include <QIcon>
#include <QString>

namespace halfstar::Icons {

enum class Id {
    Play, Stop, Record, Metronome, Pencil, Scissors, Eraser, Plus, Minus, Loop,
    ZoomIn, ZoomOut, Up, Down, Trash, Copy, Folder, Plugin, Pattern, Song, Mute, Solo, Wave
};

// Icône à deux états (normal / actif) adaptée au thème courant
QIcon get(Id id);

} // namespace halfstar::Icons

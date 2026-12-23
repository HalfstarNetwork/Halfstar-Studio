#pragma once
// The mouse pointers of Halfstar Studio: each says what will happen if you press here. They are drawn,
// white with a dark edge, so that they are seen on any colour and are the same on every system.
#include <QCursor>
#include <QImage>
#include <QString>

namespace halfstar::cursors {

enum class Kind {
    Arrow,          // the one of the system: nothing special here
    Pointer,        // a button
    Grab, Grabbing, // something that moves, and that is moved
    Copy,           // it is copied while it moves
    Move,           // in every direction
    SizeH, SizeV,   // an edge; a value that goes up and down
    Stretch,        // an edge that stretches what is inside
    Slip,           // what is inside moves, the edges stay
    Pencil, Eraser, Scissors,
    Band,           // a box that selects
    Point,          // the point of a curve
    Bend,           // the way between two points
    Fade,           // the handle of a fade
    Loop,           // the bars that repeat
    Seek,           // plays from here
    Count
};

QCursor of(Kind k);
Kind named(const QString& name);        // "pencil"... for QML; Arrow when there is no such name
QImage picture(Kind k, qreal ratio);    // 32 x 32, `ratio` pixels each
QPoint hot(Kind k);                     // the pixel that acts

} // namespace halfstar::cursors

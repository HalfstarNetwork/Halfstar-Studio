#pragma once
// Icons of instruments and effects (Browser tiles, effect chain). A plugin names its icon
// in its descriptor: "Icon": "delay".
#include "Icons.h"

class QPainter;
class QColor;

namespace halfstar::Icons {

// Draws one in a 16x16 square with the pen of the painter; false when id is not one of them
bool drawPlugin(QPainter& p, Id id, const QColor& c);

} // namespace halfstar::Icons

#pragma once
// The icons of the Analog style: what is a machine looks like one (lamps, knobs, a reel, a jack...),
// with few colours; every other sign is engraved in metal
#include "Icons.h"

#include <QPainter>

namespace halfstar::Icons {

// In a square of 16. false: there is none for this icon
bool drawObject(QPainter& p, Id id, const QColor& c);
// A plain icon (its shape, in any colour) as if it was cut in metal, and lit from above
QImage engrave(const QImage& shape, const QColor& c);

} // namespace halfstar::Icons

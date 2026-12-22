#pragma once
// The icons of the Analog style: small objects of a studio, with their materials and a light from
// above. Those that have no object of their own (arrows, window buttons...) are engraved
#include "Icons.h"

#include <QPainter>

namespace halfstar::Icons {

// In a square of 16. false: there is none for this icon
bool drawObject(QPainter& p, Id id, const QColor& c);
// A plain icon (its shape, in any colour) as if it was cut in metal, and lit from above
QImage engrave(const QImage& shape, const QColor& c);

} // namespace halfstar::Icons

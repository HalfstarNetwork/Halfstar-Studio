#pragma once
// Generates a fully original drum kit (pure synthesis) on first launch, so a
// beat can be made right away without any external sample.
#include <QString>

namespace halfstar::KitGenerator {
void ensureKit(const QString& dir);
}

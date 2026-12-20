#pragma once
// Génère au premier lancement un kit de batterie 100 % original (synthèse),
// pour pouvoir faire une prod immédiatement, sans aucun sample externe.
#include <QString>

namespace halfstar::KitGenerator {
void ensureKit(const QString& dir);
}

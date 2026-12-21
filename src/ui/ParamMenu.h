#pragma once
// What the right-click menu of every knob and fader offers: automation, LFO, macros, controllers
#include <QString>

class QMenu;

namespace halfstar {
void addParamActions(QMenu& menu, const QString& paramId);
// Moved by an LFO, a macro or a controller: shown by a dot on the knob. The project is locked by the caller
class Project;
bool isLinked(const Project& p, const QString& paramId);
} // namespace halfstar

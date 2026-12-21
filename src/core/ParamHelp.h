#pragma once
// What the knobs of instruments and effects do, in plain words (shown as hints)
#include <QString>

namespace halfstar {
// Empty when there is nothing to add to the name
QString paramHelp(const QString& name, const QString& group = {});
}

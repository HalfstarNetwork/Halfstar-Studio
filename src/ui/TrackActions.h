#pragma once
// Track actions shared by the sequencer, the arrangement and the mixer:
// adding tracks, the track context menu, the default note of a track.
#include "core/Project.h"
#include <QString>

class QMenu;
class QPoint;
class QWidget;

namespace halfstar {

// Note played by a step in the sequencer (sampler root, 808 in the scale's low octave...)
int defaultKey(int trackId);

// Adds a track and selects it. Returns its id.
int addTrack(TrackKind kind, InstrumentType type, const QString& name, const QString& samplePath = {},
             const QString& pluginPath = {});
// Fills a menu with "add track" entries (sampler, 808, synth, audio, bus...)
void fillAddTrackMenu(QMenu* menu);
// Context menu of a track (rename, color, duplicate, delete, generators...)
void showTrackMenu(int trackId, const QPoint& globalPos);
// Small square color swatch + name, for headers
QString trackKindLabel(const Track& t);

} // namespace halfstar

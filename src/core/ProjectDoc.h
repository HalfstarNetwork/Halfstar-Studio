#pragma once
// A project as a flat list of small values, so that two versions can be compared and merged:
//   "s/bpm"                  a setting of the song
//   "t/12/volume"            a setting of track 12 ("m/..." for the master)
//   "t/12/fx/40"             one of its effects
//   "n/31/k/96:60"           the note C5 at tick 96 of pattern 31
//   "c/55/start"             a setting of clip 55
//   "l/70"                 a line of the lyrics
//   "o/tracks"               the order of the tracks
// Changes made in different places never get in each other's way; for the same value, the last
// one wins. Used by undo when others edit the project too, and by the Sessions plugin.
//
// What belongs to the person and not to the song (loop section, next id) is left out.
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QString>

namespace halfstar::doc {

using Doc = QMap<QString, QJsonValue>;
using Changes = QMap<QString, QJsonValue>;      // an undefined value removes the entry

Doc flatten(const QJsonObject& project);
// Back to a project, always a valid one: what refers to something that is gone goes too.
// mine: the project shown now, for what is left out of the list
QJsonObject build(const Doc& d, const QJsonObject& mine);

Changes diff(const Doc& from, const Doc& to);
void apply(Doc& d, const Changes& c);
// c, then d on top of it
void append(Changes& c, const Changes& more);

QJsonArray toJson(const Changes& c);            // [["key", value], ["removed key"]]
Changes changesFromJson(const QJsonArray& a);

} // namespace halfstar::doc

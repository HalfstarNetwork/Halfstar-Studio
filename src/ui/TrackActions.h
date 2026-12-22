#pragma once
// Track actions shared by the sequencer, the arrangement and the mixer:
// adding tracks, the track context menu, the default note of a track.
#include "core/Presets.h"
#include "core/Project.h"
#include <QString>

class QMenu;
class QPoint;
class QWidget;

class QPainter;

namespace halfstar {

// Who else is on this track: dots that end at right. Returns the room they take
int paintTrackMarks(QPainter& p, int track, double right, double middle);


// "&" marks a shortcut letter in Qt menus: names like "Drum & bass" must double it
inline QString menuText(QString s) { return s.replace(QLatin1Char('&'), QStringLiteral("&&")); }

// Settings of a new instrument: its defaults, then the default preset of its plugin
std::vector<float> initialParams(InstrumentType type);

// Note played by a step in the sequencer (sampler root, 808 in the scale's low octave...)
int defaultKey(int trackId);

// Adds a track and selects it. Returns its id.
int addTrack(TrackKind kind, InstrumentType type, const QString& name, const QString& samplePath = {},
             const QString& pluginPath = {}, const presets::Preset* preset = nullptr);
// Adds an effect: "effect:<name>" (native) or "vst3fx:<path>|<name>". Returns its uid, 0 if refused.
int addEffectToTrack(int trackId, const QString& item);
bool isEffectItem(const QString& item);
// Asks for a new name (F2). Names are unique: a taken one gets a number.
void renameTrack(int trackId);
void freezeTrack(int trackId);               // records it, showing the progress
void sampleInstrument(int trackId, bool detailed);   // to an SFZ file, on a new track (core/OwnInstruments.h)
namespace finish { struct Goal; struct Report; }
bool finishSong(const finish::Goal& goal, finish::Report& report, QString& error);      // the master, ready to leave (core/Finish.h)
namespace mixcheck { struct Finding; }
bool checkMix(std::vector<mixcheck::Finding>& found);      // with its progress in the status bar
void roughMix();                             // every fader where such a track usually is (core/RoughMix.h)
void recordLive(int trackId);                // a new audio track that listens to it, armed
QString sourceName(const Project& p, const Track& t);    // what an audio track is recorded from in the studio, empty: a microphone
void bounceTrack(int trackId);               // to a new audio track (core/Bounce.h)
void bounceClip(int clipId);
// On a track that is picked with others (App::tracksWith), these are for all of them
void toggleSolo(int trackId, bool only);    // only: the others are no longer in solo
void toggleMute(int trackId);
void setMute(int trackId, bool on);
void duplicateTracks(const std::vector<int>& tracks);
void deleteTracks(const std::vector<int>& tracks);
void togglePadMute(int trackId, int pad);       // among the pads of its track
void togglePadSolo(int trackId, int pad, bool only);
void clearMutes();                          // no track in mute or in solo
void writePluginNotes(int trackId, int clipId = 0);     // the notes that a plugin plays, on a new track
// A copy right after the track, without its clips. Returns its id
int duplicateTrack(int trackId);
// Groups (core/Groups.h): a new one around a track; hides or shows its tracks
void groupTrack(int trackId);
void foldGroup(int trackId, bool folded);
// Layers (core/Layers.h): another instrument on the notes of a track; plays those of a track, or of none (0)
int addLayer(int trackId, InstrumentType type);
void setNotesFrom(int trackId, int from);
void showLayerMenu(int trackId, const QPoint& globalPos);
void showMachineMenu(int trackId, const QPoint& globalPos);     // the synth outside the computer that plays its notes
void moveTrack(int trackId, int beforeId);   // 0 = at the end
// Tracks kept for other songs (core/TrackFiles.h)
void saveTrack(int trackId);
int addSavedTrack(const QString& name);
// Fills a menu with "add track" entries (sampler, 808, synth, audio, bus...)
void fillAddTrackMenu(QMenu* menu);
// Context menu of a track (rename, color, duplicate, delete, generators...)
// Which outputs of an instrument (number, name) have a track of their own. said: once there is a new one
void showOutputMenu(int trackId, const std::vector<std::pair<int, QString>>& all, const QString& said);
void showTrackMenu(int trackId, const QPoint& globalPos);
// Drag and drop from the Browser. "item" is either a sound file (path or file:// URL) or an
// instrument: "native:Synth", "native:808" or "vst3:<path>|<name>".
// trackId 0 = a new track; otherwise the sound/instrument replaces the track's instrument
// (a sound dropped on a sampler just changes its sample). Returns the track id, or 0.
int dropOnTrack(int trackId, const QString& item);
// Drum pads: a sound (path or file:// URL) on a pad, "" empties it
void setPadSound(int trackId, int pad, const QString& item);
void setPadSounds(int trackId, int pad, const QStringList& items, const QString& label);     // several, in their order
// Is it a sound file / an instrument spec?
bool isSoundItem(const QString& item);
bool isBankItem(const QString& item);        // a SoundFont or an SFZ file: an instrument too
bool isInstrumentItem(const QString& item);
// Small square color swatch + name, for headers
QString trackKindLabel(const Track& t);

} // namespace halfstar

#pragma once
#include <QVariant>
// Extension points filled by plugin modules (Plugins/Tools, Plugins/Content).
//
// A module is compiled with the application, like an Unreal engine plugin in a
// monolithic build, and is started only when its plugin is enabled in the
// Plugins window. The core never calls module code directly: it only reads
// what modules registered here.
#include "NoteEffects.h"
#include "PluginOptions.h"
#include "Project.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <functional>
#include <memory>
#include <vector>

namespace halfstar {

struct NoteToolContext {
    int gridTicks = TICKS_PER_STEP;
    int scaleRoot = 0;
    ScaleType scale = ScaleType::None;
    unsigned seed = 1;
    int lengthTicks = TICKS_PER_BAR;    // length of the edited clip's pattern
    int barTicks = TICKS_PER_BAR;       // of the song: 288 in 3/4
    // What the other melodic tracks play at the same time, in the clip's own ticks: lets a
    // tool write a bassline or a melody that follows the chords
    std::vector<Note> harmony;
};

// Piano roll "Tools" menu entry (and the sequencer menu when inSequencer is set)
struct NoteTool {
    QString menuPath;   // "Arpeggiate/Up/1/16" — slashes create submenus
    QString label;      // undo label
    bool inSequencer = false;
    std::function<void(std::vector<Note>&, const NoteToolContext&)> apply;
};

// Piano roll chord mode: one click places the whole chord
struct ChordShape {
    QString name;
    std::function<std::vector<int>(int root, int scaleRoot, ScaleType scale)> keys;
};

// Sequencer "Generate" menu entry: fills a pattern row
struct PatternGenerator {
    QString menuPath;   // "Hi-hats/Trap"
    std::function<std::vector<Note>(int lengthSteps, unsigned seed)> generate;
};

// Drum groove for the sequencer: fills one row per role, on the loop section
struct GrooveRow {
    QString role;       // "kick", "snare", "clap", "hat", "openhat", "rim", "shaker", "perc", "bass"...
    QString track;      // name of the track added when the project has none for this role
    QString library, file;  // its sound: content plugin and file in Sounds/
    // One character per step: X accent, x hit, o soft, 2-8 roll, anything else is silent.
    // Shorter rows repeat.
    QString steps;
    float volume = 0.75f;
    bool cutItself = false;
};
struct Groove {
    QString name;       // "Bounce"
    QString style;      // "Trap"
    int bpm = 120;      // tempo it is made for
    float swing = 0.f;
    std::vector<GrooveRow> rows;
};

struct NoteTrack {
    QString name;
    std::vector<Note> notes;
    int written = 0;    // Track::written: semitones from what is heard to what is read
};

// Note file import/export (MIDI...)
struct NoteFileFormat {
    QString name;       // "MIDI file"
    QString filter;     // "MIDI files (*.mid *.midi)"
    QString extension;  // "mid"
    std::function<bool(const QString& path, std::vector<NoteTrack>& tracks, double* bpm, QString* error)> read;
    std::function<bool(const QString& path, const std::vector<NoteTrack>& tracks, double bpm, QString* error)> write;
};

// A project of another studio, opened and written by a plugin (core/Exchange.h). notes: what could not
// be taken over, one plain sentence each, shown to the user
namespace exchange { struct Song; }
struct ProjectFormat {
    QString id;         // "flp"
    QString name;       // "an FL Studio project"
    QString filter;     // "FL Studio projects (*.flp)"
    QString extension;  // "flp"
    std::function<bool(const QString& path, Project& p, QStringList* notes, QString* error)> read;
    std::function<bool(const QString& path, const exchange::Song& song, QStringList* notes, QString* error)> write;
};

// Compressed audio export (MP3...)
struct AudioEncoder {
    QString id;         // "mp3"
    QString name;       // "MP3"
    QString extension;  // "mp3"
    QList<int> bitrates;
    std::function<bool(const QString& path, const float* L, const float* R, size_t frames, int sampleRate,
                       int kbps, QString* error)> encode;
};

// Project template (home screen and File > New project)
struct ProjectTemplate {
    QString id;          // stable identifier, e.g. "halfstar.trap"
    QString name;        // "Trap"
    QString category;    // "Beats", "Electronic", "Songs", "Chill", "Start"
    QString genre;       // "Hip-hop", "House", "Pop", "Lo-fi"...
    QString description; // "140 BPM · rolling hats, 808 and a pluck melody"
    int bpm = 120;
    std::function<void(Project& p)> build;
};

// A page in Settings, described as data so any interface can draw it.
// fields() returns a list of maps: { id, kind: "choice" | "check" | "hint", label, options (choice), value }
struct SettingsPageSpec {
    QString name;        // "MIDI"
    QString subtitle;    // one line under the title
    std::function<QVariantList()> fields;
    std::function<void(const QString& id, const QVariant& value)> set;
};

// Something drawn by the plugin itself, in Qt Quick. The file is part of the plugin (QML in
// halfstar_add_module) and gets the controller in its "controller" property.
struct PluginView {
    QString plugin;
    QString place;       // "tab": an editor among the others; "window": a dialog, made at startup; "status": in the status bar
    QString file;        // "SessionsWindow.qml", or the full path of a file that is not compiled with the app
    QObject* controller = nullptr;
    // Tabs
    QString title {}, icon {}, tip {};
    QString key() const { return QStringLiteral("plugin-") + plugin + (id.isEmpty() ? QString() : QLatin1Char('-') + id); }
    QString id {};       // when a plugin has several tabs
};

// A piece of a word, as it is sung: "ci-" and "ty"
struct Syllable {
    QString text;
    bool goesOn = false;        // the word is not finished
};

class Extensions {
public:
    static Extensions& get();

    QList<NoteTool> noteTools;
    std::vector<NoteEffectType> noteEffects;    // in menu order
    QList<ChordShape> chordShapes;
    QList<PatternGenerator> generators;
    QList<Groove> grooves;
    QList<NoteFileFormat> noteFormats;
    QList<ProjectFormat> projectFormats;
    QList<AudioEncoder> encoders;
    QList<ProjectTemplate> templates;
    QList<SettingsPageSpec> settingsPages;
    QList<PluginAction> actions;
    QList<PluginView> views;
    // Colours shown next to the name of a track (who is working on it)
    std::function<QList<QColor>(int track)> trackMarks;
    // How the words of a line are cut to be sung, one piece for each note (Lyrics). The project is locked by the caller
    std::function<std::vector<Syllable>(const Project& p, const QString& line)> syllables;
    std::vector<std::unique_ptr<ShareTarget>> shareTargets;
    // The synths and drum machines plugged into the computer, that a track can play (Track::machine)
    std::function<QStringList()> machines;

    const AudioEncoder* encoder(const QString& id) const;
    const ProjectTemplate* projectTemplate(const QString& id) const;
};

// Fills a project from a template; an unknown or empty id gives an empty project
void buildFromTemplate(Project& p, const QString& templateId);
QString defaultTemplateId();

// ---------------------------------------------------------------------------
// Modules
// ---------------------------------------------------------------------------
class Module {
public:
    virtual ~Module() = default;
    virtual void startup() = 0; // register extensions here
    virtual void shutdown() {}
};

namespace modules {
using Factory = std::function<std::unique_ptr<Module>()>;
bool registerModule(const char* pluginName, Factory factory);
void startupAll();  // starts the modules whose plugin is enabled
void shutdownAll();
QStringList started();
} // namespace modules

} // namespace halfstar

// In a module's source file: HALFSTAR_IMPLEMENT_MODULE(MyModule, "MyPluginFolderName")
#define HALFSTAR_IMPLEMENT_MODULE(Class, PluginName)                                                          \
    static const bool s_halfstarModule_##Class = halfstar::modules::registerModule(                          \
        PluginName, [] { return std::unique_ptr<halfstar::Module>(new Class()); })

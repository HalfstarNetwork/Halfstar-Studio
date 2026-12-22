#include "Exchange.h"

#include "App.h"
#include "Arranging.h"
#include "Layers.h"
#include "Pads.h"
#include "PluginManager.h"
#include "Presets.h"

#include <QApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <algorithm>
#include <set>

namespace halfstar::exchange {

// ---------------------------------------------------------------------------
// Sounds
// ---------------------------------------------------------------------------
QString findSound(const QString& path, const QString& projectFolder) {
    const QString wanted = QString(path).replace(QLatin1Char('\\'), QLatin1Char('/'));
    const QString file = wanted.section(QLatin1Char('/'), -1);
    if (file.isEmpty()) return {};
    if (QFileInfo info(wanted); info.isAbsolute() && info.isFile()) return info.absoluteFilePath();
    if (projectFolder.isEmpty()) return {};
    const QDir dir(projectFolder);
    if (const QFileInfo beside(dir.filePath(wanted)); beside.isFile()) return QDir::cleanPath(beside.absoluteFilePath());
    // By name in the folders of the project. A project may lie among thousands of files: not for ever
    QDirIterator it(projectFolder, QDir::Files, QDirIterator::Subdirectories);
    for (int left = 20000; it.hasNext() && left > 0; --left) {
        const QString f = it.next();
        if (it.fileName().compare(file, Qt::CaseInsensitive) == 0) return f;
    }
    return {};
}

static const QStringList& ownSounds() {
    static const QStringList list = [] {
        QStringList l;
        for (const auto* d : PluginManager::instance().providers(QStringLiteral("sounds"))) {
            QDirIterator it(d->contentDir(QStringLiteral("Sounds")), { QStringLiteral("*.wav"), QStringLiteral("*.flac"), QStringLiteral("*.ogg") }, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString f = it.next(), name = f.toLower();
                if (!name.contains(QLatin1String("loop")) && !name.contains(QLatin1String("bpm")) && !name.contains(QLatin1String("reverse"))) l << f;
            }
        }
        l.sort(Qt::CaseInsensitive);
        return l;
    }();
    return list;
}

QString similarSound(const QString& name) {
    const QString n = name.toLower();
    // Words the packs do not use, and what sounds like it
    static const QList<std::pair<QString, QString>> others = {
        { "crash", "crash" }, { "ride", "ride" }, { "cymbal", "crash" }, { "triangle", "triangle" }, { "egg", "shaker" }, { "maraca", "shaker" },
        { "wood", "rim" }, { "block", "rim" }, { "stick", "rim" }, { "tom", "tom" }, { "bell", "cowbell" }, { "bd", "kick" }, { "sd", "snare" }, { "hh", "hat" } };
    const auto called = [](const QString& word) {
        for (const QString& f : ownSounds()) if (QFileInfo(f).completeBaseName().contains(word, Qt::CaseInsensitive)) return f;
        return QString();
    };
    const auto playing = [](const QString& role) {
        for (const QString& f : ownSounds()) if (pads::role(QFileInfo(f).completeBaseName()) == role) return f;
        return QString();
    };
    static const QRegularExpression edges(QStringLiteral("[^a-z]+"));
    const QStringList words = n.split(edges, Qt::SkipEmptyParts);
    for (const auto& [word, sound] : others) {
        if (word.size() > 2 ? !n.contains(word) : !words.contains(word)) continue;
        if (QString f = called(sound); !f.isEmpty()) return f;
        if (QString f = playing(sound); !f.isEmpty()) return f;
        return playing(QStringLiteral("perc"));
    }
    const QString role = pads::role(name);
    return role.isEmpty() || role == QLatin1String("bass") ? QString() : playing(role);
}

void playInstead(Track& t, const QString& name) {
    const QString n = name.toLower();
    const auto has = [&](std::initializer_list<const char*> words) { return std::any_of(words.begin(), words.end(), [&](const char* w) { return n.contains(QLatin1String(w)); }); };
    const auto use = [&](InstrumentType type) { t.type = type; t.params = defaultValues(instrumentParams(type)); };
    // Recorded instruments, in the order of Halfstar Acoustic
    int acoustic = -1;
    if (has({ "electric piano", "rhodes", "e-piano", "epiano", "wurl" })) acoustic = -1;
    else if (has({ "piano", "grand", "upright p" })) acoustic = 0;
    else if (has({ "guitar" })) acoustic = 1;
    else if (has({ "contrabass", "double bass", "upright bass", "acoustic bass" })) acoustic = 2;
    else if (has({ "cello" })) acoustic = 4;
    else if (has({ "violin", "string", "orchestr", "str_" })) acoustic = 3;
    else if (has({ "flute", "whistle", "recorder" })) acoustic = 5;
    else if (has({ "trumpet", "brass", "horn", "trombone", "tuba" })) acoustic = 6;
    else if (has({ "harp" })) acoustic = 7;
    else if (has({ "marimba", "xylo", "kalimba", "mallet" })) acoustic = 8;
    else if (has({ "glock", "bell", "celesta", "music box" })) acoustic = 9;
    if (const InstrumentType type = instrumentForFeature(QStringLiteral("instrument:Acoustic")); acoustic >= 0 && !instrumentParams(type).empty()) {
        use(type);
        t.params[0] = float(acoustic);
        return;
    }
    use(InstrumentType::Synth);
    const QString kind = has({ "bass", "sub", "808" }) ? QStringLiteral("Bass") : has({ "pad", "choir", "voice", "ooh", "aah", "ahh", "atmos", "ambient" }) ? QStringLiteral("Pad")
                       : has({ "lead", "solo", "saw" }) ? QStringLiteral("Lead") : has({ "pluck", "arp" }) ? QStringLiteral("Pluck") : QStringLiteral("Keys");
    for (const auto& preset : presets::list(presets::kindFor(InstrumentType::Synth)))
        if (preset.factory && preset.type == kind) { presets::apply(preset, t.params); break; }
}

// ---------------------------------------------------------------------------
// Clips
// ---------------------------------------------------------------------------
int addPattern(Project& p, std::vector<Note> notes, int length) {
    Pattern pattern;
    pattern.id = p.newId();
    pattern.length = std::max(1, length);
    pattern.notes = std::move(notes);
    std::stable_sort(pattern.notes.begin(), pattern.notes.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
    p.patterns.push_back(std::move(pattern));
    return p.patterns.back().id;
}

Clip& addClip(Project& p, int track, int pattern, int start, int length, int offset) {
    Clip c;
    c.id = p.newId();
    c.track = track;
    c.patternId = pattern;
    c.start = std::max(0, start);
    c.length = std::max(1, length);
    c.offset = std::max(0, offset);
    p.clips.push_back(c);
    return p.clips.back();
}

// ---------------------------------------------------------------------------
// The song, for a file of another studio
// ---------------------------------------------------------------------------
bool describe(Song& song, const QString& folder, const std::function<bool(double)>& progress, QString* error) {
    auto& a = App::get();
    if (!QDir().mkpath(folder)) { if (error) *error = QStringLiteral("The folder of the sounds could not be made."); return false; }
    // Written aside first: what an earlier export left must not be taken for the tracks of this one
    QTemporaryDir aside(QDir(folder).filePath(QStringLiteral("recording-XXXXXX")));
    AudioEngine::ExportOptions opt;
    opt.stemsDir = aside.path();
    if (!aside.isValid() || !a.engine().exportSong(opt, progress, error)) return false;

    auto g = a.project().lock();
    const Project& p = a.project();
    song = {};
    song.title = p.title;
    song.bpm = p.bpm;
    song.tempos = p.tempos;
    song.meter = p.meter;
    song.markers = p.markers;
    song.length = p.songLengthTicks();
    song.rate = int(a.engine().sampleRate());
    song.level = p.master.muted ? 0.f : p.master.volume * p.master.volume * 1.4125f;
    const QStringList files = QDir(aside.path()).entryList({ QStringLiteral("*.wav") }, QDir::Files);
    const auto keep = [&](const QString& from, const QString& name) {
        const QString to = QDir(folder).filePath(name);
        QFile::remove(to);
        SampleCache::instance().forget(QDir::cleanPath(QFileInfo(to).absoluteFilePath()));
        return QFile::copy(from, to) ? QDir::cleanPath(QFileInfo(to).absoluteFilePath()) : QString();
    };
    for (size_t i = 0; i < p.tracks.size(); ++i) {
        const Track& t = p.tracks[i];
        if (t.kind == TrackKind::Bus) continue;
        Line line;
        line.name = t.name;
        line.color = t.color;
        line.instrument = t.isInstrument();
        line.muted = t.muted;
        // The number in front is the place of the track
        const QString number = QStringLiteral("%1 - ").arg(int(i) + 1, 2, 10, QLatin1Char('0'));
        for (const QString& f : files) {
            if (!f.startsWith(number)) continue;
            line.recording = keep(QDir(aside.path()).filePath(f), f);
            if (const SamplePtr s = SampleCache::decodeFile(line.recording, float(song.rate))) line.seconds = s->seconds();
        }
        if (t.isInstrument() && t.type == InstrumentType::Sampler && t.slicePoints.empty() && QFileInfo(t.samplePath).isFile())
            line.sound = keep(t.samplePath, QStringLiteral("%1sound of %2").arg(number, QFileInfo(t.samplePath).fileName()));
        // The other studios have no layers: each of them gets the notes
        const int from = layers::source(p, t.id);
        const std::vector<Note> own = line.instrument ? arranging::songNotes(p, t.id) : std::vector<Note>();
        const std::vector<Note> theirs = from ? arranging::songNotes(p, from) : std::vector<Note>();
        for (const Clip& c : p.clips) {
            const bool layered = from && c.track == from;
            if ((c.track != t.id && !layered) || c.muted || c.type == ClipType::Automation) continue;
            const std::vector<Note>& notes = layered ? theirs : own;
            Part part { c.start, c.length, c.name, {} };
            for (const Note& n : notes) if (n.start >= c.start && n.start < c.start + c.length) { part.notes.push_back(n); part.notes.back().start -= c.start; }
            line.parts.push_back(std::move(part));
        }
        std::sort(line.parts.begin(), line.parts.end(), [](const Part& x, const Part& y) { return x.start < y.start; });
        song.lines.push_back(std::move(line));
    }
    return true;
}

// ---------------------------------------------------------------------------
// Open and save
// ---------------------------------------------------------------------------
const ProjectFormat* formatOf(const QString& path) {
    for (const auto& f : Extensions::get().projectFormats) if (f.extension.compare(QFileInfo(path).suffix(), Qt::CaseInsensitive) == 0) return &f;
    return nullptr;
}

bool open(const ProjectFormat& format, const QString& path, QStringList* notes, QString* error) {
    Project p;
    p.clear();
    p.title = QFileInfo(path).completeBaseName();
    if (!format.read(path, p, notes, error)) return false;
    p.removeUnusedPatterns();
    p.sortMarkers();
    p.loopStart = 0;
    p.loopEnd = std::max(p.meter.barTicks(), std::min(p.songLengthTicks(), 4 * p.meter.barTicks()));
    p.looping = false;
    App::get().takeProject(p);
    return true;
}

bool save(const ProjectFormat& format, const QString& path, const std::function<bool(double)>& progress, QStringList* notes, QString* error) {
    const QFileInfo info(path);
    Song song;
    if (!describe(song, info.absoluteDir().filePath(info.fileName() + QStringLiteral(" sounds")), progress, error)) return false;
    return format.write(path, song, notes, error);
}

static const ProjectFormat* formatNamed(const QString& id) {
    for (const auto& f : Extensions::get().projectFormats) if (f.id == id) return &f;
    return nullptr;
}

static void tell(const QString& title, const QString& done, const QStringList& notes) {
    QMessageBox box(QMessageBox::Information, title, done, QMessageBox::Ok);
    if (!notes.isEmpty()) box.setInformativeText(QStringLiteral("• ") + notes.join(QStringLiteral("\n• ")));
    box.exec();
}

void openWith(const QString& formatId, QString path) {
    const ProjectFormat* f = formatNamed(formatId);
    if (!f) return;
    const QString title = QStringLiteral("Open %1").arg(f->name);
    if (path.isEmpty()) path = QFileDialog::getOpenFileName(nullptr, title, {}, f->filter);
    if (path.isEmpty()) return;
    QStringList notes;
    QString error;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = open(*f, path, &notes, &error);
    QApplication::restoreOverrideCursor();
    if (!ok) { QMessageBox::warning(nullptr, title, error); return; }
    tell(title, QStringLiteral("%1 is open. Save it to keep it as a Halfstar project: the original file is never changed.").arg(QFileInfo(path).fileName()), notes);
}

void saveWith(const QString& formatId) {
    const ProjectFormat* f = formatNamed(formatId);
    if (!f) return;
    auto& a = App::get();
    const QString title = QStringLiteral("Export as %1").arg(f->name);
    QString name;
    { auto g = a.project().lock(); name = a.project().title; }
    QString path = QFileDialog::getSaveFileName(nullptr, title, name + QLatin1Char('.') + f->extension, f->filter);
    if (path.isEmpty()) return;
    if (QFileInfo(path).suffix().compare(f->extension, Qt::CaseInsensitive) != 0) path += QLatin1Char('.') + f->extension;
    QStringList notes;
    QString error;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = save(*f, path, [&](double done) {
        emit a.statusMessage(QStringLiteral("Recording the tracks… %1 %").arg(int(done * 100)));
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        return true;
    }, &notes, &error);
    QApplication::restoreOverrideCursor();
    if (!ok) { QMessageBox::warning(nullptr, title, error); return; }
    emit a.statusMessage(QStringLiteral("Saved %1").arg(QFileInfo(path).fileName()));
    tell(title, QStringLiteral("%1 is saved, with its sounds in the folder next to it. Keep them together.").arg(QFileInfo(path).fileName()), notes);
}

} // namespace halfstar::exchange

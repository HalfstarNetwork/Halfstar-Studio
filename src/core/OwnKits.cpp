#include "OwnKits.h"
#include "App.h"
#include "ProjectStore.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QRandomGenerator>
#include <algorithm>

namespace halfstar::ownkits {

static const QStringList kSounds { "*.wav", "*.mp3", "*.flac", "*.ogg", "*.aif", "*.aiff" };

QString folder() { return App::userDir() + QStringLiteral("/Kits"); }

static QString pathOf(const QString& name) {
    return QStringLiteral("%1/%2/%2.hskit").arg(folder(), ProjectStore::sanitize(name));
}

QStringList list() {
    QStringList out;
    for (const QFileInfo& d : QDir(folder()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase))
        if (exists(d.fileName())) out << d.fileName();
    return out;
}

bool exists(const QString& name) { return QFileInfo::exists(pathOf(name)); }

static void copyKit(const Track& from, Track& to) {
    to.params = from.params;
    to.padSamples = from.padSamples;
    to.padMore = from.padMore;
    for (PadMore& m : to.padMore) m.muted = m.solo = false;
}

bool save(const Track& t, const QString& name, QString* error) {
    const QString path = pathOf(name), place = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(place)) { if (error) *error = QStringLiteral("Could not create the folder of the kit."); return false; }
    Project own;
    own.title = QFileInfo(path).completeBaseName();
    const int id = own.addTrack(TrackKind::Instrument, InstrumentType::DrumPads, own.title).id;
    copyKit(t, *own.track(id));
    ProjectStore::collectSamples(own, place);
    return own.save(path, error);
}

bool load(const QString& name, Track& into, QString* error) {
    Project own;
    if (!own.load(pathOf(name), error)) return false;
    for (const Track& t : own.tracks) if (pads::is(t)) { copyKit(t, into); return true; }
    if (error) *error = QStringLiteral("There are no drum pads in it.");
    return false;
}

bool trash(const QString& name) { return exists(name) && QFile::moveToTrash(QFileInfo(pathOf(name)).absolutePath()); }

// "Kick 2" before "Kick 10", on every system (QCollator only counts where the system does)
static bool before(const QString& a, const QString& b) {
    qsizetype i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (a[i].isDigit() && b[j].isDigit()) {
            while (i < a.size() && a[i] == QLatin1Char('0')) ++i;
            while (j < b.size() && b[j] == QLatin1Char('0')) ++j;
            const qsizetype i0 = i, j0 = j;
            while (i < a.size() && a[i].isDigit()) ++i;
            while (j < b.size() && b[j].isDigit()) ++j;
            if (i - i0 != j - j0) return i - i0 < j - j0;
            if (const int c = QStringView(a).mid(i0, i - i0).compare(QStringView(b).mid(j0, j - j0))) return c < 0;
        } else {
            const QChar x = a[i++].toCaseFolded(), y = b[j++].toCaseFolded();
            if (x != y) return x < y;
        }
    }
    if (a.size() - i != b.size() - j) return a.size() - i < b.size() - j;
    return a < b;
}

static QString nameOf(const QString& file) { return QFileInfo(file).completeBaseName(); }

bool fromFolder(const QString& root, Track& into, bool shuffled) {
    std::vector<pads::Drum> all;
    QDirIterator it(root, kSounds, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext() && all.size() < 20000) {
        const QString file = it.next(), inside = QDir(root).relativeFilePath(file).toLower();
        // One-shots only: a loop is not a drum, nor is a recording of several minutes
        if (inside.contains(QLatin1String("loop")) || inside.contains(QLatin1String("bpm")) || it.fileInfo().size() > 4'000'000) continue;
        QString role = pads::role(nameOf(file));
        // "Kicks/Deep 03.wav"
        for (QString up = QFileInfo(inside).path(); role.isEmpty() && up != QLatin1String("."); up = QFileInfo(up).path()) role = pads::role(QFileInfo(up).fileName());
        all.push_back({ file, role });
    }
    if (std::none_of(all.begin(), all.end(), [](const pads::Drum& d) { return !d.role.isEmpty(); })) return false;
    std::sort(all.begin(), all.end(), [&](const pads::Drum& a, const pads::Drum& b) { return before(a.file, b.file); });
    if (shuffled) std::shuffle(all.begin(), all.end(), *QRandomGenerator::global());
    pads::fill(into, std::move(all));
    return true;
}

QString neighbour(const QString& file, int step) {
    const QFileInfo here(file);
    QStringList names = here.dir().entryList(kSounds, QDir::Files);
    if (const QString role = pads::role(here.completeBaseName()); !role.isEmpty()) names.removeIf([&](const QString& n) { return pads::role(nameOf(n)) != role; });
    std::sort(names.begin(), names.end(), before);
    const int count = int(names.size()), at = int(names.indexOf(here.fileName()));
    if (count < 2 || at < 0) return {};
    return here.dir().filePath(names[((at + step) % count + count) % count]);
}

} // namespace halfstar::ownkits

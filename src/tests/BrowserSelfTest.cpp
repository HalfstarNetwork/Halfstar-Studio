// The Browser: folders of the user, favourites, files that come and go, instruments of their own
#include "SamplingSelfTest.h"
#include "audio/SoundBank.h"
#include "core/App.h"
#include "core/OwnInstruments.h"
#include "quick/Browser.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>
#include <functional>

namespace halfstar {

namespace {
int failures = 0;
void check(bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; }

bool waitFor(const std::function<bool()>& done, int ms = 8000) {
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return done();
}

void tone(const QString& path) {
    std::vector<float> x(24000);
    for (size_t i = 0; i < x.size(); ++i) x[i] = float(0.4 * std::sin(double(i) * 0.05) * std::exp(-double(i) / 6000));
    QDir().mkpath(QFileInfo(path).absolutePath());
    SampleCache::writeWav(path, x.data(), x.data(), int(x.size()), 48000, 24);
}

QStringList names(const BrowserModel& m) {
    QStringList l;
    for (int i = 0; i < m.rowCount(); ++i) l << m.data(m.index(i), BrowserModel::NameRole).toString();
    return l;
}
int placeOf(const BrowserModel& m, const QString& path) {
    for (int i = 0; i < m.places().size(); ++i) if (m.places()[i].toMap().value("path").toString() == path) return i;
    return -1;
}

// The settings of the user come back at the end
struct Settings {
    const QStringList keys { "browser/folders", "browser/favorites", "browser/lastPlace", "browser/instrumentStyle" };
    QVariantMap before;
    Settings() { for (const QString& k : keys) if (QSettings().contains(k)) before[k] = QSettings().value(k); }
    ~Settings() { for (const QString& k : keys) if (before.contains(k)) QSettings().setValue(k, before[k]); else QSettings().remove(k); }
};
} // namespace

int runBrowserSelfTest() {
    failures = 0;
    const Settings settings;
    App::get().engine().prepareOffline();
    QTemporaryDir dir;
    const QString mine = QDir(dir.path()).canonicalPath() + QStringLiteral("/My sounds");
    tone(mine + QStringLiteral("/Drums/zzqkick one.wav"));
    tone(mine + QStringLiteral("/zzqpad.wav"));
    const QString lonely = QDir(dir.path()).canonicalPath() + QStringLiteral("/Elsewhere/zzqlonely.wav");
    tone(lonely);
    const QString many = QDir(dir.path()).canonicalPath() + QStringLiteral("/Many");
    QDir().mkpath(many);
    for (int i = 0; i < 310; ++i) { QFile f(many + QStringLiteral("/crowd %1.wav").arg(i)); f.open(QIODevice::WriteOnly); }
    QSettings().setValue("browser/folders", QStringList { mine, many });
    QSettings().setValue("browser/favorites", QStringList { lonely });
    QSettings().setValue("browser/instrumentStyle", QString());
    BrowserModel m;
    m.choosePlace(placeOf(m, QStringLiteral("styles:")));
    check(names(m).contains(QStringLiteral("My sounds")), "the folders of the user are with the packs");
    m.setSearch(QStringLiteral("zzq"));
    check(waitFor([&] { return names(m) == QStringList { "zzqkick one", "zzqpad" }; }), "and their sounds are found by the same search");
    m.setSearch(QStringLiteral("drums zzq"));
    check(names(m) == QStringList { "zzqkick one" }, "by the name of their folder too");
    m.choosePlace(placeOf(m, QStringLiteral("favorites:")));
    m.setSearch(QStringLiteral("lonely"));
    check(names(m) == QStringList { "zzqlonely" }, "favourites of any folder can be searched");
    m.setSearch(QStringLiteral("crowd"));
    m.choosePlace(placeOf(m, QStringLiteral("styles:")));
    check(m.rowCount() == 300 && m.more(), "a search with too many sounds says so");
    m.setSearch(QString());
    check(!m.more(), "not the list of the packs");
    // New files, in an open folder, without losing the others
    m.choosePlace(placeOf(m, mine));
    m.toggle(0);
    const QStringList before = names(m);
    int resets = 0;
    QObject::connect(&m, &QAbstractItemModel::modelReset, &m, [&] { ++resets; });
    tone(mine + QStringLiteral("/Drums/zzqsnare.wav"));
    check(before == QStringList { "Drums", "zzqkick one", "zzqpad" } && waitFor([&] { return names(m) == QStringList { "Drums", "zzqkick one", "zzqsnare", "zzqpad" }; }) && !resets, "a new file appears in its open folder");
    QFile::remove(mine + QStringLiteral("/zzqpad.wav"));
    check(waitFor([&] { return names(m) == QStringList { "Drums", "zzqkick one", "zzqsnare" }; }), "one that is deleted goes away");
    // An instrument of their own
    QString error;
    const auto find = [&](const QString& file) {
        for (const QVariant& v : m.instruments()) if (v.toMap().value("file").toString() == file) return v.toMap();
        return QVariantMap();
    };
    const QString made = own::fromRecordings({ mine + QStringLiteral("/Drums/zzqkick one.wav"), mine + QStringLiteral("/Drums/zzqsnare.wav") }, &error);
    check(!made.isEmpty() && waitFor([&] { return !find(made).isEmpty(); }) && m.instruments().first().toMap().value("type") == QStringLiteral("Your instruments"), "an instrument that was just made is in the Browser");
    m.toggleFileFavorite(made);
    m.setInstrumentStyle(QStringLiteral("favorites:"));
    check(find(made).value("favorite").toBool(), "it can be a favourite");
    const auto preset = soundbank::load(made, 0);
    if (preset) { const auto keys = soundbank::keysToTry(*preset); check(keys[0] >= 0 && (keys[1] > keys[0] || keys[1] < 0), "keys to hear it"); }
    if (made.startsWith(own::folder() + QLatin1Char('/'))) QDir(QFileInfo(made).absolutePath()).removeRecursively();
    check(waitFor([&] { return find(made).isEmpty(); }), "deleted, it goes away");
    // Heard with a click: the engine renders it by hand, there may be no sound card here
    {
        auto& engine = App::get().engine();
        const QString kit = own::fromRecordings({ mine + QStringLiteral("/Drums/zzqkick one.wav") }, &error);
        engine.setPreviewVolume(1);
        m.previewFile(kit);
        float loudest = 0;
        waitFor([&] {
            std::vector<float> out(2 * 512, 0.f);
            engine.audioCallback(out.data(), 512);
            for (const float v : out) loudest = std::max(loudest, std::abs(v));
            return loudest > 0.01f;
        });
        check(loudest > 0.01f, "an SFZ file is heard before it is used");
        m.stop();
        if (kit.startsWith(own::folder() + QLatin1Char('/'))) QDir(QFileInfo(kit).absolutePath()).removeRecursively();
    }
    return failures;
}

} // namespace halfstar

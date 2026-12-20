// Halfstar Studio — music production workstation.
// Licensed under the Apache License 2.0, see LICENSE.
#include "core/App.h"
#include "core/CrashHandler.h"
#include "core/ProjectStore.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QMessageBox>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>

int main(int argc, char* argv[]) {
    QApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QApplication app(argc, argv);
    {
        QString music = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
        if (music.isEmpty()) music = QDir::homePath();
        halfstar::CrashHandler::install(music + QStringLiteral("/Halfstar Studio/Crash Reports"));
    }
    QApplication::setOrganizationName(QStringLiteral("Halfstar"));
    QApplication::setApplicationName(QStringLiteral("Halfstar Studio"));
    QApplication::setApplicationVersion(QStringLiteral(HALFSTAR_VERSION));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/halfstar.png")));
    QApplication::setStyle(QStringLiteral("Fusion"));

    halfstar::Theme::instance().apply(QSettings().value("ui/theme", QStringLiteral("Dark")).toString());

    halfstar::App::create();

    // Automation modes (tests, continuous integration)
    //   --export <file.wav|.mp3>   renders the demo project and exits
    //   --screenshot <file.png>    grabs the main window and exits
    const QStringList args = QApplication::arguments();
    //   --selftest-projects         exercises the project library (create, save, rename, duplicate, versions)
    if (args.contains(QStringLiteral("--selftest-projects"))) {
        using namespace halfstar;
        auto& a = App::get();
        a.engine().prepareOffline();
        QString err;
        int failures = 0;
        auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s %s\n", ok ? "PASS" : "FAIL", what, ok ? "" : qPrintable(err)); failures += !ok; };
        const QString p1 = ProjectStore::createProject(QStringLiteral("Selftest Drill"), TemplateStyle::Drill, &err);
        check(!p1.isEmpty() && QFileInfo::exists(p1), "create project");
        check(a.openProject(p1, &err), "open project");
        a.commit(QStringLiteral("edit"));
        check(a.saveProject(p1, &err), "save project");
        check(a.saveProject(p1, &err), "save again");
        check(!ProjectStore::versions(p1).isEmpty(), "versions kept");
        const QString dup = ProjectStore::duplicateProject(p1, &err);
        check(QFileInfo::exists(dup), "duplicate");
        QString renamed;
        check(ProjectStore::renameProject(dup, QStringLiteral("Selftest Renamed"), &renamed, &err) && QFileInfo::exists(renamed), "rename");
        int found = 0;
        for (auto& i : ProjectStore::listProjects()) found += i.title.startsWith(QStringLiteral("Selftest"));
        check(found >= 2, "list projects");
        a.newProject(TemplateStyle::Afro);
        check(a.saveAsNew(QStringLiteral("Selftest Afro"), &err), "save untitled as new");
        App::destroy();
        return failures ? 1 : 0;
    }
    const int exportIdx = int(args.indexOf(QStringLiteral("--export")));
    if (exportIdx > 0 && exportIdx + 1 < args.size()) {
        auto& a = halfstar::App::get();
        a.engine().prepareOffline(); // no sound card needed to render
        { auto g = a.project().lock(); a.project().songMode = true; }
        halfstar::AudioEngine::ExportOptions opt;
        opt.wavPath = args[exportIdx + 1];
        if (opt.wavPath.endsWith(".mp3")) { opt.mp3Path = opt.wavPath; opt.wavPath.clear(); }
        QString e;
        const bool ok = a.engine().exportSong(opt, nullptr, &e);
        if (!ok) fprintf(stderr, "Export failed: %s\n", qPrintable(e));
        a.engine().shutdown();
        halfstar::App::destroy();
        return ok ? 0 : 1;
    }
    QString err;
    const bool audioOk = halfstar::App::get().engine().start(&err);

    if (args.contains(QStringLiteral("--screenshot"))) app.setProperty("automation", true);
    int code;
    {
        halfstar::MainWindow w;
        w.show();
        if (!audioOk)
            QMessageBox::warning(&w, QStringLiteral("Audio"),
                                 QStringLiteral("%1\nYou can still compose and export.").arg(err));
        if (args.size() > 1 && QFileInfo::exists(args[1])) w.openFile(args[1]);
        const int shotIdx = int(args.indexOf(QStringLiteral("--screenshot")));
        if (shotIdx > 0) app.setProperty("automation", true);
        if (args.contains(QStringLiteral("--home"))) w.showHome();
        if (shotIdx > 0 && shotIdx + 1 < args.size()) {
            const QString out = args[shotIdx + 1];
            QTimer::singleShot(1500, &w, [&w, out] { w.grab().save(out); QApplication::quit(); });
        }
        code = app.exec();
    }
    halfstar::App::get().engine().shutdown();
    halfstar::App::destroy();
    return code;
}

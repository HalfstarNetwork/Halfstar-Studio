// Halfstar Studio — station de production musicale.
// Licence Apache 2.0, voir le fichier LICENSE.
#include "core/App.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QFileInfo>
#include <QFont>
#include <QMessageBox>
#include <QSettings>
#include <QTimer>

int main(int argc, char* argv[]) {
    QApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("Halfstar"));
    QApplication::setApplicationName(QStringLiteral("Halfstar Studio"));
    QApplication::setApplicationVersion(QStringLiteral(HALFSTAR_VERSION));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/halfstar.png")));
    QApplication::setStyle(QStringLiteral("Fusion"));
#ifdef _WIN32
    QFont f(QStringLiteral("Segoe UI"), 9);
    QApplication::setFont(f);
#endif

    halfstar::Theme::instance().apply(QSettings().value("ui/theme", QStringLiteral("Halfstar")).toString());

    halfstar::App::create();

    // Modes d'automatisation (tests, intégration continue)
    //   --export <fichier.wav>      exporte la prod de démo puis quitte
    //   --screenshot <fichier.png>  capture la fenêtre principale puis quitte
    const QStringList args = QApplication::arguments();
    const int exportIdx = int(args.indexOf(QStringLiteral("--export")));
    if (exportIdx > 0 && exportIdx + 1 < args.size()) {
        auto& a = halfstar::App::get();
        a.engine().start();
        { auto g = a.project().lock(); a.project().songMode = true; }
        halfstar::AudioEngine::ExportOptions opt;
        opt.wavPath = args[exportIdx + 1];
        if (opt.wavPath.endsWith(".mp3")) { opt.mp3Path = opt.wavPath; opt.wavPath.clear(); }
        QString e;
        const bool ok = a.engine().exportSong(opt, nullptr, &e);
        if (!ok) fprintf(stderr, "Échec de l'export : %s\n", qPrintable(e));
        a.engine().shutdown();
        halfstar::App::destroy();
        return ok ? 0 : 1;
    }
    QString err;
    const bool audioOk = halfstar::App::get().engine().start(&err);

    int code;
    {
        halfstar::MainWindow w;
        w.show();
        if (!audioOk)
            QMessageBox::warning(&w, QStringLiteral("Audio"),
                                 QStringLiteral("%1\nTu peux quand même composer et exporter.").arg(err));
        if (args.size() > 1 && QFileInfo::exists(args[1])) w.openFile(args[1]);
        const int shotIdx = int(args.indexOf(QStringLiteral("--screenshot")));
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

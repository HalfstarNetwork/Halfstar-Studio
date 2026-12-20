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
    QString err;
    const bool audioOk = halfstar::App::get().engine().start(&err);

    int code;
    {
        halfstar::MainWindow w;
        w.show();
        if (!audioOk)
            QMessageBox::warning(&w, QStringLiteral("Audio"),
                                 QStringLiteral("%1\nTu peux quand même composer et exporter.").arg(err));
        const QStringList args = QApplication::arguments();
        if (args.size() > 1 && QFileInfo::exists(args[1])) w.openFile(args[1]);
        code = app.exec();
    }
    halfstar::App::get().engine().shutdown();
    halfstar::App::destroy();
    return code;
}

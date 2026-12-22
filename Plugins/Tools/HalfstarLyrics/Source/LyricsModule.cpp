// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Lyrics — the words of the song, written, timed and sung next to the music.
#include "LyricsController.h"
#include "SheetView.h"
#include "core/App.h"
#include "core/Extensions.h"
#include "core/PluginManager.h"
#include "quick/Studio.h"

#include <QtQml>

namespace halfstar {

class LyricsModule : public Module {
public:
    void startup() override {
        const QString name = QStringLiteral("HalfstarLyrics");
        if (const auto* d = PluginManager::instance().find(name)) lyrics::Speech::get().load(d->contentDir(QStringLiteral("Words")));
        // Made when the interface needs it: the rest of the application is ready by then
        qmlRegisterSingletonType<lyrics::LyricsController>("Halfstar.Lyrics", 1, 0, "Lyrics", [](QQmlEngine* e, QJSEngine*) -> QObject* { return new lyrics::LyricsController(e); });
        qmlRegisterType<lyrics::SheetView>("Halfstar.Lyrics", 1, 0, "SheetView");
        auto& x = Extensions::get();
        x.syllables = [](const Project& p, const QString& line) { return lyrics::cut(line, lyrics::languageOf(p)); };
        PluginView tab { name, QStringLiteral("tab"), QStringLiteral("LyricsPanel.qml") };
        tab.title = QStringLiteral("Lyrics");
        tab.icon = QStringLiteral("lyrics");
        tab.tip = QStringLiteral("The words of the song: write them, time them, sing them");
        x.views.push_back(tab);
        const QString key = tab.key();
        QObject::connect(&App::get(), &App::lyricsRequested, &App::get(), [key] { if (auto* s = Studio::instance()) emit s->panelRequested(key); });
        x.actions.push_back({ name, QStringLiteral("Lyrics: write the words"), QStringLiteral("lyrics"), QStringLiteral("arrangement"), QStringLiteral("Lyrics\nThe words of the song: write them, time them, sing them"),
                              [key] { if (auto* s = Studio::instance()) emit s->panelRequested(key); } });
    }
};

HALFSTAR_IMPLEMENT_MODULE(LyricsModule, "HalfstarLyrics");

} // namespace halfstar

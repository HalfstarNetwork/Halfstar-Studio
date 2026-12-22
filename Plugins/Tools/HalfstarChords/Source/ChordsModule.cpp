// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Chords — a tab to find the chords of a song, one card for each.
#include "ChordBoard.h"
#include "core/Extensions.h"
#include "quick/Studio.h"

#include <QtQml>

namespace halfstar {

class ChordsModule : public Module {
public:
    void startup() override {
        const QString name = QStringLiteral("HalfstarChords");
        qmlRegisterSingletonType<ChordBoard>("Halfstar.Chords", 1, 0, "Chords", [](QQmlEngine* e, QJSEngine*) -> QObject* { return new ChordBoard(e); });
        auto& x = Extensions::get();
        PluginView tab { name, QStringLiteral("tab"), QStringLiteral("ChordsPanel.qml") };
        tab.title = QStringLiteral("Chords");
        tab.icon = QStringLiteral("chord");
        tab.tip = QStringLiteral("The chords of the selected track: find them, change them, give them a rhythm");
        x.views.push_back(tab);
        const QString key = tab.key();
        x.actions.push_back({ name, QStringLiteral("Chords: find a progression"), QStringLiteral("chord"), QStringLiteral("pianoroll"), QStringLiteral("Chords\nThe chords of this track as cards: find them, change them, give them a rhythm"),
                              [key] { if (auto* s = Studio::instance()) emit s->panelRequested(key); } });
    }
};

HALFSTAR_IMPLEMENT_MODULE(ChordsModule, "HalfstarChords");

} // namespace halfstar

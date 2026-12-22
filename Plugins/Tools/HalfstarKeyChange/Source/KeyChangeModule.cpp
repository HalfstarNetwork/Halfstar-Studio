// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Change the Key — a song, or some of its bars, higher, lower or in another scale.
#include "KeyBoard.h"
#include "core/App.h"
#include "core/Extensions.h"

namespace halfstar {

class KeyChangeModule : public Module {
public:
    void startup() override {
        const QString name = QStringLiteral("HalfstarKeyChange");
        auto* b = m_board = new KeyBoard(&App::get());
        auto& x = Extensions::get();
        const QString tip = QStringLiteral("Change the key\nThe whole song higher or lower, to suit a voice, or some bars only, for a last chorus a tone higher");
        for (const char* place : { "arrangement", "pianoroll" })
            x.actions.push_back({ name, QStringLiteral("Change the key…"), QStringLiteral("tune"), QLatin1String(place), tip, [b] { b->start(); } });
        x.views.push_back({ name, QStringLiteral("window"), QStringLiteral("KeyChangeWindow.qml"), b });
    }
    void shutdown() override {
        delete m_board;
        m_board = nullptr;
    }

private:
    KeyBoard* m_board = nullptr;
};

HALFSTAR_IMPLEMENT_MODULE(KeyChangeModule, "HalfstarKeyChange");

} // namespace halfstar

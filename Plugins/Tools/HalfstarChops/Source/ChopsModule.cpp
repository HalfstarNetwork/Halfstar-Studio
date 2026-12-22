// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Vocal Chops — a syllable that becomes an instrument, from the Sound menu of audio clips.
#include "ChopBoard.h"
#include "core/App.h"
#include "core/Extensions.h"

namespace halfstar {

class ChopsModule : public Module {
public:
    void startup() override {
        const QString name = QStringLiteral("HalfstarChops");
        auto* b = m_board = new ChopBoard(&App::get());
        auto& x = Extensions::get();
        x.actions.push_back({ name, QStringLiteral("Make a vocal chop…"), QStringLiteral("mic"), QStringLiteral("audioclip"),
                              QStringLiteral("A syllable of this voice becomes an instrument, and sings a melody over your chords"), [b] { b->start(); } });
        x.views.push_back({ name, QStringLiteral("window"), QStringLiteral("ChopsWindow.qml"), b });
    }
    void shutdown() override {
        delete m_board;
        m_board = nullptr;
    }

private:
    ChopBoard* m_board = nullptr;
};

HALFSTAR_IMPLEMENT_MODULE(ChopsModule, "HalfstarChops");

} // namespace halfstar

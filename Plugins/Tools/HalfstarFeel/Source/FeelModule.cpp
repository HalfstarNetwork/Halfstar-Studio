// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Feel — the timing and the accents of a record, a loop or a track, given to other notes.
#include "FeelBoard.h"
#include "core/App.h"
#include "core/Extensions.h"

namespace halfstar {

class FeelModule : public Module {
public:
    void startup() override {
        const QString name = QStringLiteral("HalfstarFeel");
        auto* b = m_board = new FeelBoard(App::userDir() + QStringLiteral("/Feels.json"), &App::get());
        auto& x = Extensions::get();
        x.actions.push_back({ name, QStringLiteral("Feel: swing, or play like a record…"), QStringLiteral("clock"), QStringLiteral("sequencer"),
                              QStringLiteral("Feel\nGives your notes the timing and the accents of a swing, of another track or of a record"), [b] { b->start(); } });
        x.actions.push_back({ name, QStringLiteral("Play my notes like it…"), QStringLiteral("clock"), QStringLiteral("audioclip"),
                              QStringLiteral("The timing and the accents of this recording, given to the notes of other tracks"), [b] { b->startFromClip(); } });
        x.views.push_back({ name, QStringLiteral("window"), QStringLiteral("FeelWindow.qml"), b });
    }
    void shutdown() override {
        delete m_board;
        m_board = nullptr;
    }

private:
    FeelBoard* m_board = nullptr;
};

HALFSTAR_IMPLEMENT_MODULE(FeelModule, "HalfstarFeel");

} // namespace halfstar

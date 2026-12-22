// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Transitions — what leads from one part of a song to the next.
#include "TransitionBoard.h"
#include "core/App.h"
#include "core/Extensions.h"

namespace halfstar {

class TransitionsModule : public Module {
public:
    void startup() override {
        const QString name = QStringLiteral("HalfstarTransitions");
        auto* b = m_board = new TransitionBoard(&App::get());
        auto& x = Extensions::get();
        x.actions.push_back({ name, QStringLiteral("Add a transition…"), QStringLiteral("speed"), QStringLiteral("arrangement"),
                              QStringLiteral("Transition\nA rising noise, a fall, an impact, a filter that opens, a fade or an echo on the last word, to lead to the next part of the song"), [b] { b->start(); } });
        x.views.push_back({ name, QStringLiteral("window"), QStringLiteral("TransitionsWindow.qml"), b });
    }
    void shutdown() override {
        delete m_board;
        m_board = nullptr;
    }

private:
    TransitionBoard* m_board = nullptr;
};

HALFSTAR_IMPLEMENT_MODULE(TransitionsModule, "HalfstarTransitions");

} // namespace halfstar

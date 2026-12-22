// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Ideas — a few bars with their tracks, for any other song.
#include "IdeaBoard.h"
#include "core/App.h"
#include "core/Extensions.h"

namespace halfstar {

class IdeasModule : public Module {
public:
    void startup() override {
        const QString name = QStringLiteral("HalfstarIdeas");
        auto* b = m_board = new IdeaBoard(&App::get());
        auto& x = Extensions::get();
        x.actions.push_back({ name, QStringLiteral("My ideas…"), QStringLiteral("star"), QStringLiteral("arrangement"),
                              QStringLiteral("My ideas\nKeep the bars of the loop section with their tracks, and bring them into any other song"), [b] { b->start(); } });
        x.views.push_back({ name, QStringLiteral("window"), QStringLiteral("IdeasWindow.qml"), b });
    }
    void shutdown() override {
        delete m_board;
        m_board = nullptr;
    }

private:
    IdeaBoard* m_board = nullptr;
};

HALFSTAR_IMPLEMENT_MODULE(IdeasModule, "HalfstarIdeas");

} // namespace halfstar

// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Backing Vocals — a voice that sings along with itself, from the Sound menu of audio clips.
#include "ChoirBoard.h"
#include "core/App.h"
#include "core/Extensions.h"

namespace halfstar {

class ChoirModule : public Module {
public:
    void startup() override {
        const QString name = QStringLiteral("HalfstarChoir");
        auto* b = m_board = new ChoirBoard(&App::get());
        auto& x = Extensions::get();
        x.actions.push_back({ name, QStringLiteral("Add backing vocals…"), QStringLiteral("mic"), QStringLiteral("audioclip"),
                              QStringLiteral("The same singer, a third higher, a sixth lower, an octave below: with the chords of the song"), [b] { b->start(); } });
        x.views.push_back({ name, QStringLiteral("window"), QStringLiteral("ChoirWindow.qml"), b });
    }
    void shutdown() override {
        delete m_board;
        m_board = nullptr;
    }

private:
    ChoirBoard* m_board = nullptr;
};

HALFSTAR_IMPLEMENT_MODULE(ChoirModule, "HalfstarChoir");

} // namespace halfstar

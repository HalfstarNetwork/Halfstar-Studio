// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Split a Sound — the parts of a sample on tracks of their own, from the Sound menu of audio clips.
#include "Splitter.h"
#include "core/App.h"
#include "core/Extensions.h"

namespace halfstar {

class SplitModule : public Module {
public:
    void startup() override {
        const QString name = QStringLiteral("HalfstarSplit");
        auto* s = m_splitter = new Splitter(&App::get());
        auto& x = Extensions::get();
        x.actions.push_back({ name, QStringLiteral("Split into drums, notes, voice…"), QStringLiteral("crossfade"), QStringLiteral("audioclip"),
                              QStringLiteral("The parts of a sample, each on its own track"), [s] { s->start(); } });
        x.views.push_back({ name, QStringLiteral("window"), QStringLiteral("SplitWindow.qml"), s });
    }
    void shutdown() override {
        delete m_splitter;
        m_splitter = nullptr;
    }

private:
    Splitter* m_splitter = nullptr;
};

HALFSTAR_IMPLEMENT_MODULE(SplitModule, "HalfstarSplit");

} // namespace halfstar

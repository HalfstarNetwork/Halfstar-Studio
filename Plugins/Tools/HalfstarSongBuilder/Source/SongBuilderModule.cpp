// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Song Builder — from the loop section to a whole song.
#include "SongBuilder.h"
#include "core/App.h"
#include "core/Extensions.h"

namespace halfstar {

class SongBuilderModule : public Module {
public:
    void startup() override {
        const QString name = QStringLiteral("HalfstarSongBuilder");
        auto* b = m_builder = new SongBuilder(&App::get());
        auto& x = Extensions::get();
        x.actions.push_back({ name, QStringLiteral("Build a song from the loop…"), QStringLiteral("song"), QStringLiteral("arrangement"),
                              QStringLiteral("Build a song\nThe bars of the loop section become a whole song, with an intro, verses, choruses and an ending"), [b] { b->start(); } });
        x.views.push_back({ name, QStringLiteral("window"), QStringLiteral("SongBuilderWindow.qml"), b });
    }
    void shutdown() override {
        delete m_builder;
        m_builder = nullptr;
    }

private:
    SongBuilder* m_builder = nullptr;
};

HALFSTAR_IMPLEMENT_MODULE(SongBuilderModule, "HalfstarSongBuilder");

} // namespace halfstar

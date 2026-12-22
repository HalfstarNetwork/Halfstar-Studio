// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Tunings — music that is not made of twelve equal steps.
#include "TuningBoard.h"
#include "core/App.h"
#include "core/Extensions.h"

namespace halfstar {

class TuningsModule : public Module {
public:
    void startup() override {
        const QString name = QStringLiteral("HalfstarTunings");
        auto* b = m_board = new TuningBoard(&App::get());
        auto& x = Extensions::get();
        x.actions.push_back({ name, QStringLiteral("Tuning of the song…"), QStringLiteral("tune"), QStringLiteral("pianoroll"),
                              QStringLiteral("Tuning\nQuarter tones, old temperaments, an A of 432 Hz: how high the keys sound, for the whole song"), [b] { b->start(); } });
        x.views.push_back({ name, QStringLiteral("window"), QStringLiteral("TuningsWindow.qml"), b });
    }
    void shutdown() override {
        delete m_board;
        m_board = nullptr;
    }

private:
    TuningBoard* m_board = nullptr;
};

HALFSTAR_IMPLEMENT_MODULE(TuningsModule, "HalfstarTunings");

} // namespace halfstar

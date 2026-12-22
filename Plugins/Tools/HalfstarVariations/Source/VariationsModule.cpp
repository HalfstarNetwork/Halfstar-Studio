// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Variations — the same bars again, a little different.
#include "VariationBoard.h"
#include "core/App.h"
#include "core/Extensions.h"

namespace halfstar {

class VariationsModule : public Module {
public:
    void startup() override {
        const QString name = QStringLiteral("HalfstarVariations");
        auto* b = m_board = new VariationBoard(&App::get());
        auto& x = Extensions::get();
        const QString tip = QStringLiteral("Variation\nChanges a few notes in the bars of the loop section, and nowhere else: a second verse that is not the first one again");
        x.actions.push_back({ name, QStringLiteral("Make a variation of these bars…"), QStringLiteral("dice"), QStringLiteral("pianoroll"), tip, [b] { b->start(); } });
        x.actions.push_back({ name, QStringLiteral("Make a variation of the loop section…"), QStringLiteral("dice"), QStringLiteral("arrangement"), tip, [b] { b->start(); } });
        x.views.push_back({ name, QStringLiteral("window"), QStringLiteral("VariationsWindow.qml"), b });
    }
    void shutdown() override {
        delete m_board;
        m_board = nullptr;
    }

private:
    VariationBoard* m_board = nullptr;
};

HALFSTAR_IMPLEMENT_MODULE(VariationsModule, "HalfstarVariations");

} // namespace halfstar

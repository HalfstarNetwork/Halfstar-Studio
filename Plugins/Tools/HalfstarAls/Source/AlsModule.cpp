// Sets of Ableton Live (.als)
#include "Als.h"
#include "quick/Studio.h"

namespace halfstar {

class AlsModule : public Module {
public:
    void startup() override {
        auto& x = Extensions::get();
        const QString plugin = QStringLiteral("HalfstarAls"), id = QStringLiteral("als");
        x.projectFormats.push_back({ id, QStringLiteral("an Ableton Live set"), QStringLiteral("Ableton Live sets (*.als)"), id, als::read, als::write });
        x.actions.push_back({ plugin, QStringLiteral("Open an Ableton Live set (.als)…"), QStringLiteral("folder"), {}, QStringLiteral("Its clips, notes and samples, as a new song"),
                              [id] { if (auto* s = Studio::instance(); !s || s->maybeSave()) exchange::openWith(id); } });
        x.actions.push_back({ plugin, QStringLiteral("Export the song as .als…"), QStringLiteral("save"), {}, QStringLiteral("The notes and a recording of each track, for Ableton Live"),
                              [id] { exchange::saveWith(id); } });
    }
};

HALFSTAR_IMPLEMENT_MODULE(AlsModule, "HalfstarAls");

} // namespace halfstar

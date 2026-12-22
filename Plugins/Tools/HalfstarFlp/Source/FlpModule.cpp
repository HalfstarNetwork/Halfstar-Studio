// Projects of FL Studio (.flp)
#include "Flp.h"
#include "quick/Studio.h"

namespace halfstar {

class FlpModule : public Module {
public:
    void startup() override {
        auto& x = Extensions::get();
        const QString plugin = QStringLiteral("HalfstarFlp"), id = QStringLiteral("flp");
        x.projectFormats.push_back({ id, QStringLiteral("an FL Studio project"), QStringLiteral("FL Studio projects (*.flp)"), id, flp::read, flp::write });
        x.actions.push_back({ plugin, QStringLiteral("Open an FL Studio project (.flp)…"), QStringLiteral("folder"), {}, QStringLiteral("Its notes, patterns, playlist and samples, as a new song"),
                              [id] { if (auto* s = Studio::instance(); !s || s->maybeSave()) exchange::openWith(id); } });
        x.actions.push_back({ plugin, QStringLiteral("Export the song as .flp…"), QStringLiteral("save"), {}, QStringLiteral("The notes and a recording of each track, for FL Studio"),
                              [id] { exchange::saveWith(id); } });
    }
};

HALFSTAR_IMPLEMENT_MODULE(FlpModule, "HalfstarFlp");

} // namespace halfstar

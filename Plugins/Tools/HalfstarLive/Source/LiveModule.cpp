// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Live — a tab where the clips of a song are launched by hand.
#include "LiveView.h"
#include "core/App.h"
#include "core/Extensions.h"
#include "core/MidiLinks.h"

#include <QtQml>

namespace halfstar {

class LiveModule : public Module {
public:
    void startup() override {
        qmlRegisterType<LiveView>("Halfstar.Live", 1, 0, "LiveView");
        QObject::connect(&MidiLinks::instance(), &MidiLinks::launched, &App::get(), &LiveView::launchParam);
        PluginView tab { QStringLiteral("HalfstarLive"), QStringLiteral("tab"), QStringLiteral("LivePanel.qml") };
        tab.title = QStringLiteral("Live");
        tab.icon = QStringLiteral("grid");
        tab.tip = QStringLiteral("Launch the clips of the song by hand, to improvise or to find its order");
        Extensions::get().views.push_back(tab);
    }
};

HALFSTAR_IMPLEMENT_MODULE(LiveModule, "HalfstarLive");

} // namespace halfstar

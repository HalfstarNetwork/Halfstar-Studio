// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Meters — a tab that shows the sound of a track: stereo, wave and spectrum over time.
#include "MeterFeed.h"
#include "SpectrogramMeter.h"
#include "StereoMeter.h"
#include "WaveMeter.h"
#include "core/Extensions.h"

#include <QtQml>

namespace halfstar {

class MetersModule : public Module {
public:
    void startup() override {
        qmlRegisterSingletonType<MeterFeed>("Halfstar.Meters", 1, 0, "Meters", [](QQmlEngine* engine, QJSEngine*) -> QObject* {
            auto* feed = &MeterFeed::instance();
            engine->setObjectOwnership(feed, QQmlEngine::CppOwnership);
            return feed;
        });
        qmlRegisterType<StereoMeter>("Halfstar.Meters", 1, 0, "StereoMeter");
        qmlRegisterType<WaveMeter>("Halfstar.Meters", 1, 0, "WaveMeter");
        qmlRegisterType<SpectrogramMeter>("Halfstar.Meters", 1, 0, "SpectrogramMeter");
        PluginView tab { QStringLiteral("HalfstarMeters"), QStringLiteral("tab"), QStringLiteral("MetersPanel.qml") };
        tab.title = QStringLiteral("Meters");
        tab.icon = QStringLiteral("stereo");
        tab.tip = QStringLiteral("See the sound of a track or of the master: stereo, wave and spectrum");
        Extensions::get().views.push_back(tab);
    }
};

HALFSTAR_IMPLEMENT_MODULE(MetersModule, "HalfstarMeters");

} // namespace halfstar

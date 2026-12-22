// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Voice Editor — the notes that are sung in an audio clip, on a keyboard, to move them one by one.
#include "VoiceView.h"
#include "core/Extensions.h"
#include "quick/Studio.h"

#include <QtQml>

namespace halfstar {

class VoiceModule : public Module {
public:
    void startup() override {
        qmlRegisterType<VoiceView>("Halfstar.Voice", 1, 0, "VoiceView");
        PluginView tab { QStringLiteral("HalfstarVoice"), QStringLiteral("tab"), QStringLiteral("VoicePanel.qml") };
        tab.title = QStringLiteral("Voice");
        tab.icon = QStringLiteral("tune");
        tab.tip = QStringLiteral("Move the notes of a voice one by one");
        Extensions::get().views.push_back(tab);
        Extensions::get().actions.push_back({ QStringLiteral("HalfstarVoice"), QStringLiteral("Correct its notes one by one"), QStringLiteral("tune"), QStringLiteral("audioclip"),
                                              QStringLiteral("For one voice, or an instrument that plays one note at a time"), [] { if (auto* s = Studio::instance()) emit s->panelRequested(QStringLiteral("plugin-HalfstarVoice")); } });
    }
};

HALFSTAR_IMPLEMENT_MODULE(VoiceModule, "HalfstarVoice");

} // namespace halfstar

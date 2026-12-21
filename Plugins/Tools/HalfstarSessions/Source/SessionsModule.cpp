// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Sessions — several people on the same project, live.
#include "SessionsController.h"
#include "core/App.h"
#include "core/Extensions.h"

namespace halfstar {

class SessionsModule : public Module {
public:
    void startup() override {
        const QString name = QStringLiteral("HalfstarSessions");
        auto* c = m_controller = new sessions::SessionsController(&App::get());
        auto& x = Extensions::get();
        x.actions.push_back({ name, QStringLiteral("Session: work together…"), QStringLiteral("people"), {}, QStringLiteral("Work on this project with other people, live"), [c] { emit c->openRequested(); } });
        x.views.push_back({ name, QStringLiteral("window"), QStringLiteral("SessionsWindow.qml"), c });
        x.views.push_back({ name, QStringLiteral("status"), QStringLiteral("SessionsStatus.qml"), c });
        x.trackMarks = [c](int track) { return c->marks(track); };
    }
    void shutdown() override {
        Extensions::get().trackMarks = {};
        delete m_controller;
        m_controller = nullptr;
    }

private:
    sessions::SessionsController* m_controller = nullptr;
};

HALFSTAR_IMPLEMENT_MODULE(SessionsModule, "HalfstarSessions");

} // namespace halfstar

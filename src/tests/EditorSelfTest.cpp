// Uses the editors as a hand would: mouse gestures
#include "EditorSelfTest.h"
#include "core/App.h"
#include "core/Automation.h"
#include "quick/ArrangementStyle.h"
#include "quick/ArrangementView.h"
#include "quick/Hints.h"

#include <QCoreApplication>
#include <QMouseEvent>
#include <QQuickWindow>
#include <cmath>
#include <cstdio>

namespace halfstar {

namespace {
void send(QQuickItem& view, QEvent::Type type, QPointF at, Qt::MouseButton button, Qt::KeyboardModifiers mods) {
    QMouseEvent e(type, at, at, at, button, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, mods);
    QCoreApplication::sendEvent(&view, &e);
}
void drag(QQuickItem& view, QPointF from, QPointF to, Qt::KeyboardModifiers mods = Qt::NoModifier) {
    send(view, QEvent::MouseButtonPress, from, Qt::LeftButton, mods);
    for (int i = 1; i <= 4; ++i) send(view, QEvent::MouseMove, from + (to - from) * i / 4.0, Qt::NoButton, mods);
    send(view, QEvent::MouseButtonRelease, to, Qt::LeftButton, mods);
}
void click(QQuickItem& view, QPointF at) { drag(view, at, at); }
} // namespace

int runEditorSelfTest() {
    const Hints hints;                      // the editors talk to it
    int failures = 0;
    auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    auto& a = App::get();
    a.engine().prepareOffline();

    // Automation in the Arrangement
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        int track, clip;
        {
            auto g = p.lock();
            p.clips.clear();
            p.loopEnd = 4 * TICKS_PER_BAR;
            track = p.tracks.front().id;
        }
        clip = a.createAutomation(QStringLiteral("tr/%1/vol").arg(track));
        { auto g = p.lock(); p.clip(clip)->points = { { 0, 0.2f }, { 4 * TICKS_PER_BAR, 0.8f } }; }
        a.notifyChanged(false);
        a.commit(QStringLiteral("test"));
        QQuickWindow window;            // never shown
        ArrangementView view(window.contentItem());
        view.setSize(QSizeF(1200, 800));
        const auto area = [&] {
            for (const auto& r : view.rows())
                if (!r.param.isEmpty()) return ClipPainter::automationArea(QRectF(view.xOf(0), r.y + 1, 4 * TICKS_PER_BAR * view.pxPerTick, r.h - 2));
            return QRectF();
        };
        const auto at = [&](double tick, double value) { return QPointF(view.xOf(tick), area().bottom() - value * area().height()); };
        const auto points = [&] { return p.clip(clip)->points; };

        click(view, at(TICKS_PER_BAR + 3, 0.9));
        check(points().size() == 3 && points()[1].tick == TICKS_PER_BAR && std::abs(points()[1].value - 0.9f) < 0.02f, "a click adds a point, on the grid");
        drag(view, at(TICKS_PER_BAR, 0.9), at(2 * TICKS_PER_BAR + 2, 0.4));
        check(points().size() == 3 && points()[1].tick == 2 * TICKS_PER_BAR && std::abs(points()[1].value - 0.4f) < 0.02f, "a point is dragged");
        drag(view, at(2 * TICKS_PER_BAR, 0.4), at(3 * TICKS_PER_BAR, 0.6), Qt::ShiftModifier);
        check(points()[1].tick == 2 * TICKS_PER_BAR && std::abs(points()[1].value - 0.6f) < 0.02f, "Shift: only up and down");
        const float middle = (points()[0].value + points()[1].value) / 2;
        drag(view, at(TICKS_PER_BAR, middle), at(TICKS_PER_BAR, middle - 0.12));
        check(points().size() == 3 && points()[0].curve > 0.05f && std::abs(automation::valueAt(points(), TICKS_PER_BAR) - (middle - 0.12f)) < 0.02f, "the way between two points is bent");
        a.undo();
        check(points()[0].curve == 0.f, "and straight again with undo");
        view.setTool(int(ArrangementView::Tool::Eraser));
        click(view, at(2 * TICKS_PER_BAR, points()[1].value));
        check(p.clip(clip) && points().size() == 2, "the eraser takes a point, not the clip");
    }
    fprintf(stderr, failures ? "SELFTEST FAILED\n" : "SELFTEST OK\n");
    a.engine().shutdown();
    return failures;
}

} // namespace halfstar

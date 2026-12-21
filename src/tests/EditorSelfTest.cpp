// Uses the editors as a hand would: mouse gestures
#include "EditorSelfTest.h"
#include "core/App.h"
#include "core/Automation.h"
#include "quick/ArrangementStyle.h"
#include "quick/ArrangementView.h"
#include "quick/Hints.h"
#include "quick/PianoRollView.h"
#include "quick/SequencerView.h"

#include <QCoreApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QQuickWindow>
#include <cmath>
#include <cstdio>
#include <set>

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
    // Piano roll: what was selected may be gone after undo; paste, quantize and tools stay in the pattern
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        int track;
        { auto g = p.lock(); p.clips.clear(); p.patterns.clear(); p.loopStart = 0; p.loopEnd = TICKS_PER_BAR; track = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Roll")).id; }
        const int clip = [&] { auto g = p.lock(); return p.addNoteClip(track, 0, 2 * TICKS_PER_BAR, TICKS_PER_BAR).id; }();
        a.notifyChanged(true);
        a.selectTrack(track);
        a.selectClip(clip);
        a.commit(QStringLiteral("test"));
        QQuickWindow window;
        PianoRollView roll(window.contentItem());
        roll.setSize(QSizeF(1200, 700));
        const auto notes = [&]() -> std::vector<Note>& { return p.pattern(p.clip(clip)->patternId)->notes; };
        const auto key = [&](int k, Qt::KeyboardModifiers mods = Qt::NoModifier) {
            QKeyEvent e(QEvent::KeyPress, k, mods);
            QCoreApplication::sendEvent(&roll, &e);
        };
        const auto at = [&](int tick, int k) { return QPointF(roll.xOf(tick) + 2 - roll.scrollX, roll.yOf(k) + 2 - roll.scrollY); };
        roll.ensureVisibleKey(60);
        for (int i = 0; i < 4; ++i) click(roll, at(i * 96, 60 + i));
        check(notes().size() == 4 && roll.selection.size() == 1, "notes are drawn");
        a.undo();
        a.undo();
        for (const int k : { Qt::Key_Up, Qt::Key_Right }) key(k);
        key(Qt::Key_D, Qt::ControlModifier);
        key(Qt::Key_C, Qt::ControlModifier);
        key(Qt::Key_Delete);
        check(notes().size() == 2 && notes()[0].key == 60, "keys after undo do not touch notes that are gone");

        { auto g = p.lock(); Note n; n.start = 10; n.length = 20; notes() = { n }; }
        emit a.notesChanged(0);
        key(Qt::Key_A, Qt::ControlModifier);
        key(Qt::Key_C, Qt::ControlModifier);
        for (int i = 0; i < 2; ++i) key(Qt::Key_V, Qt::ControlModifier);
        std::set<int> starts;
        for (const Note& n : notes()) starts.insert(n.start);
        check(notes().size() == 3 && starts.size() == 3, "pasting twice does not pile the notes up");

        { auto g = p.lock(); Note n; n.start = TICKS_PER_BAR - 3; n.length = 40; notes() = { n }; }
        emit a.notesChanged(0);
        key(Qt::Key_Q, Qt::ControlModifier);
        check(notes()[0].start == 0, "a late note is quantized to the start of the loop, not out of it");
        { auto g = p.lock(); notes()[0].start = TICKS_PER_BAR - 24; }
        roll.editNotes(QStringLiteral("Louder"), [](std::vector<Note>& n) { for (Note& x : n) x.velocity = 1.f; });
        check(p.pattern(p.clip(clip)->patternId)->length == TICKS_PER_BAR, "a tool that moves nothing keeps the length of the pattern");
        roll.editNotes(QStringLiteral("Longer"), [](std::vector<Note>& n) { n.push_back(n[0]); n.back().start = TICKS_PER_BAR + 10; });
        check(p.pattern(p.clip(clip)->patternId)->length == 2 * TICKS_PER_BAR, "a tool that writes further makes room");
    }
    // Sequencer: notes that were loosened or recorded a little off are still the step they are on
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        const int track = p.tracks.front().id;
        {
            auto g = p.lock();
            p.clips.clear();
            const int id = p.addNoteClip(track, 0, TICKS_PER_BAR).patternId;
            Note n;
            n.start = 4 * TICKS_PER_STEP + 5;
            p.pattern(id)->notes = { n };
        }
        a.notifyChanged(true);
        QQuickWindow window;
        SequencerView view(window.contentItem());
        view.setSize(QSizeF(1200, 500));
        Note n;
        check(view.readStep(track, 4, &n) && !view.readStep(track, 5, &n), "a note a little late is shown on its step");
        click(view, QPointF(view.stepX(4) + 4, SequencerView::RULER_H + 10));
        check(p.pattern(p.clips.front().patternId)->notes.empty(), "a click takes it away");
    }
    fprintf(stderr, failures ? "SELFTEST FAILED\n" : "SELFTEST OK\n");
    a.engine().shutdown();
    return failures;
}

} // namespace halfstar

// Uses the editors as a hand would: mouse gestures
#include "EditorSelfTest.h"
#include "core/Turns.h"
#include "core/App.h"
#include "core/Automation.h"
#include "core/Groups.h"
#include "core/PluginManager.h"
#include "core/Arranging.h"
#include "core/Section.h"
#include "audio/Sample.h"
#include "core/StepTools.h"
#include "core/Modulation.h"
#include "core/NoteEdits.h"
#include "quick/ArrangementStyle.h"
#include "quick/ArrangementView.h"
#include "quick/Controllers.h"
#include "quick/EffectGraphItem.h"
#include "quick/Hints.h"
#include "quick/Items.h"
#include "quick/PianoRollView.h"
#include "../../Plugins/Tools/HalfstarLive/Source/LiveView.h"
#include "../../Plugins/Tools/HalfstarVoice/Source/VoiceView.h"
#include <QTemporaryDir>
#include <QPainter>
#include "quick/SequencerView.h"
#include "quick/LfoItem.h"
#include "ui/TrackActions.h"
#include "core/Takes.h"
#include "core/Gestures.h"
#include "core/NoteRecorder.h"
#include "core/Playing.h"
#include "quick/StepGraph.h"
#include "quick/TakesItem.h"
#include "quick/Studio.h"
#include "quick/WaveShapeItem.h"
#include "ui/TrackActions.h"

#include <QAccessible>
#include <QCoreApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QImage>
#include <QMenu>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QSettings>
#include <QWheelEvent>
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
    // The words of the song, under the bars
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        QQuickWindow window;
        ArrangementView view(window.contentItem());
        view.setSize(QSizeF(1200, 800));
        const double without = view.rows().front().y;
        { auto g = p.lock(); p.lyrics = { { p.newId(), -1, QStringLiteral("[Verse]") }, { p.newId(), TICKS_PER_BAR, QStringLiteral("one") }, { p.newId(), 2 * TICKS_PER_BAR, QStringLiteral("two") }, { p.newId(), 4 * TICKS_PER_BAR, QStringLiteral("three") } }; }
        a.notifyChanged(false);
        a.commit(QStringLiteral("test"));
        check(view.topMargin() == ArrangementView::RULER_H + ArrangementView::LYRICS_H && view.rows().front().y == without + ArrangementView::LYRICS_H, "timed lyrics have their place above the tracks");
        const auto at = [&](double tick) { return QPointF(view.xOf(tick) + 3, ArrangementView::RULER_H + 9); };
        const int steps = int(a.history().size());
        click(view, at(2 * TICKS_PER_BAR + 40));
        check(std::abs(a.engine().positionTicks() - 2 * TICKS_PER_BAR) < 1 && int(a.history().size()) == steps, "a click on a line goes where it begins, and changes nothing");
        drag(view, at(2 * TICKS_PER_BAR), at(3 * TICKS_PER_BAR + 5));
        check(p.lyrics[2].tick == 3 * TICKS_PER_BAR && int(a.history().size()) == steps + 1, "a line is dragged, on the grid");
        drag(view, at(3 * TICKS_PER_BAR), at(6 * TICKS_PER_BAR));
        check(p.lyrics[2].tick == 4 * TICKS_PER_BAR - 1 && p.lyrics[3].tick == 4 * TICKS_PER_BAR, "but not over the next one");
        a.undo();
        a.undo();
        check(p.lyrics[2].tick == 2 * TICKS_PER_BAR, "undo");
        const int clips = int(p.clips.size());
        click(view, at(9 * TICKS_PER_BAR));
        check(int(p.clips.size()) == clips, "nothing is written on the tracks behind");
        { auto g = p.lock(); p.lyrics.clear(); }
        a.notifyChanged(false);
        check(view.topMargin() == ArrangementView::RULER_H && view.rows().front().y == without, "without lyrics, the place is given back");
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
        {
            // The section fills the window, whatever its size, until another zoom is chosen
            PianoRollView other(window.contentItem());
            other.setSize(QSizeF(700, 500));
            a.notifyChanged(false);
            other.zoomToFit();
            const auto end = [&] { return other.xOf(section::length(p)); };
            const bool narrow = std::abs(end() - 700) < 30;
            other.setSize(QSizeF(900, 500));
            const bool wide = std::abs(end() - 900) < 30;
            other.zoomBy(Qt::Horizontal, 0.7, 300);
            const double chosen = other.pxPerTick;
            other.setSize(QSizeF(700, 500));
            check(narrow && wide && other.pxPerTick == chosen, "the piano roll fills its window, and keeps a zoom that was chosen");
        }
        a.undo();
        a.undo();
        for (const int k : { Qt::Key_Up, Qt::Key_Right }) key(k);
        key(Qt::Key_D, Qt::ControlModifier);
        key(Qt::Key_C, Qt::ControlModifier);
        key(Qt::Key_Delete);
        check(notes().size() == 2 && notes()[0].key == 60, "keys after undo do not touch notes that are gone");

        { auto g = p.lock(); Note n; n.start = 10; n.length = 20; notes() = { n }; }
        emit a.notesChanged(0);
        // The mouse pointer says what it does: it writes, takes a note, its end, takes notes away
        {
            const auto shape = [&](cursors::Kind k) {
                const QCursor is = roll.cursor(), wanted = cursors::of(k);
                return is.shape() == Qt::BitmapCursor && is.pixmap().toImage() == wanted.pixmap().toImage();
            };
            const auto right = [&](QEvent::Type type, QPointF to) { QMouseEvent e(type, to, to, to, Qt::RightButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::RightButton, Qt::NoModifier); QCoreApplication::sendEvent(&roll, &e); };
            const auto over = [&](QPointF to) { QHoverEvent e(QEvent::HoverMove, to, to, to); QCoreApplication::sendEvent(&roll, &e); };
            const QPointF empty = at(200, 64);
            over(empty);
            const bool writes = shape(cursors::Kind::Pencil);
            right(QEvent::MouseButtonPress, empty);
            const bool takes = shape(cursors::Kind::Eraser);
            right(QEvent::MouseButtonRelease, empty);
            const bool again = shape(cursors::Kind::Pencil);
            over(QPointF(roll.xOf(20) - roll.scrollX, roll.yOf(notes()[0].key) + 4 - roll.scrollY));
            check(writes && takes && again && shape(cursors::Kind::Grab), "the mouse pointer says what a click does: write, take away, hold");
        }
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

        // By hand: edges, copies, off the grid
        const auto draw = [&](std::vector<Note> list) { { auto g = p.lock(); notes() = std::move(list); } emit a.notesChanged(0); roll.selection.clear(); };
        const auto note = [](int start, int length, int k) { Note n; n.start = start; n.length = length; n.key = k; return n; };
        const auto grab = [&](double tick, int k) { return QPointF(roll.xOf(0) + tick * roll.pxPerTick - roll.scrollX, roll.yOf(k) + 5 - roll.scrollY); };
        roll.setSnapIndex(2);
        draw({ note(96, 96, 60) });
        const double inside = 2 / roll.pxPerTick;
        drag(roll, grab(96 + inside, 60), grab(48 + inside, 60));
        check(notes()[0].start == 48 && notes()[0].length == 144, "the left edge moves the start, and not the end");
        drag(roll, grab(192 - inside, 60), grab(144 - inside, 60));
        check(notes()[0].start == 48 && notes()[0].length == 96, "the right edge moves the end");
        drag(roll, grab(96, 60), grab(96 + 7, 62), Qt::AltModifier);
        check(notes()[0].key == 62 && notes()[0].start % TICKS_PER_STEP != 0, "Alt: off the grid");
        draw({ note(0, 48, 60), note(0, 48, 64) });
        key(Qt::Key_A, Qt::ControlModifier);
        drag(roll, grab(24, 60), grab(24 + 96, 60), Qt::ControlModifier);
        check(notes().size() == 4 && notes()[0].start == 0 && notes()[2].start == 96 && notes()[3].start == 96 && roll.selection == std::set<int> { 2, 3 }, "Ctrl+drag copies the selection");
        drag(roll, grab(24 + 96, 60), grab(24 + 96, 60), Qt::ControlModifier);
        check(notes().size() == 4 && roll.selection == std::set<int> { 3 }, "Ctrl+click takes a note out of the selection");
        draw({ note(0, 5, 60) });
        drag(roll, grab(4, 60), grab(4, 60));
        check(notes()[0].length == 5, "a click on a short note does not make it longer");
        send(roll, QEvent::MouseButtonPress, grab(200, 70), Qt::LeftButton, Qt::NoModifier);
        send(roll, QEvent::MouseButtonRelease, grab(200, 70), Qt::LeftButton, Qt::NoModifier);
        send(roll, QEvent::MouseButtonDblClick, grab(200, 70), Qt::LeftButton, Qt::NoModifier);
        send(roll, QEvent::MouseButtonRelease, grab(200, 70), Qt::LeftButton, Qt::NoModifier);
        check(notes().size() == 2 && !notes()[1].slide, "two quick clicks draw a note that does not slide");

        // Chords stay in the scale, and keep their shape at the end of the keyboard
        roll.setScale(0, int(ScaleType::Major));
        roll.setSnapToScale(true);
        draw({ note(0, 96, 60), note(0, 96, 64), note(0, 96, 67) });
        key(Qt::Key_A, Qt::ControlModifier);
        key(Qt::Key_Up);
        check(notes()[0].key == 62 && notes()[1].key == 65 && notes()[2].key == 69, "a chord goes to the next one of the scale");
        drag(roll, grab(48, 62), grab(48, 60));
        check(notes()[0].key == 60 && notes()[1].key == 64 && notes()[2].key == 67, "and back, with the mouse");
        roll.setSnapToScale(false);
        for (int i = 0; i < 7; ++i) key(Qt::Key_Up, Qt::ShiftModifier);
        check(notes()[2].key == 127 && notes()[2].key - notes()[0].key == 7, "a chord keeps its shape at the end of the keyboard");

        // Split, join, mute
        draw({ note(0, 192, 60), note(96, 96, 64) });
        a.engine().setPosition(48);
        key(Qt::Key_S, Qt::ShiftModifier);
        check(notes().size() == 3 && notes()[0].length == 48 && notes()[2].start == 48 && notes()[2].length == 144, "Shift+S cuts the note under the playhead");
        roll.selection = { 0, 2 };
        key(Qt::Key_J, Qt::ShiftModifier);
        check(notes().size() == 2 && notes()[0].length == 192 && roll.selection == std::set<int> { 0 }, "Shift+J puts it back together");
        key(Qt::Key_M, Qt::ShiftModifier);
        check(notes()[0].mute && !notes()[1].mute, "Shift+M mutes a note");
        Project copy;
        check(copy.fromJson(p.toJson()) && copy.pattern(p.clip(clip)->patternId)->notes[0].mute && !copy.pattern(p.clip(clip)->patternId)->notes[1].mute, "and it is saved");
        key(Qt::Key_M, Qt::ShiftModifier);
        check(!notes()[0].mute, "again: it is heard");

        // From a clip to another
        const int second = [&] { auto g = p.lock(); p.loopEnd = 4 * TICKS_PER_BAR; return p.addNoteClip(track, 2 * TICKS_PER_BAR, TICKS_PER_BAR).id; }();
        a.notifyChanged(true);
        draw({ note(48, 48, 60) });
        key(Qt::Key_A, Qt::ControlModifier);
        key(Qt::Key_C, Qt::ControlModifier);
        a.selectClip(second);
        key(Qt::Key_V, Qt::ControlModifier);
        const auto& there = p.pattern(p.clip(second)->patternId)->notes;
        check(there.size() == 1 && there[0].start == 48, "notes are pasted at the same place in another clip");
        a.selectClip(clip);

        // A line in the velocity lane
        draw({ note(0, 24, 60), note(96, 24, 60), note(192, 24, 60) });
        VelocityView lane(window.contentItem());
        lane.setSize(QSizeF(1200, 76));
        lane.setRoll(&roll);
        drag(lane, QPointF(roll.xOf(0) - roll.scrollX, 68 * 0.9), QPointF(roll.xOf(192) - roll.scrollX, 0), Qt::ShiftModifier);
        check(std::abs(notes()[0].velocity - 0.1f) < 0.03f && std::abs(notes()[1].velocity - 0.55f) < 0.03f && notes()[2].velocity > 0.97f, "Shift+drag in the velocity lane draws a crescendo");
        // One quick move over the three
        drag(lane, QPointF(roll.xOf(0) - roll.scrollX + 1, 34), QPointF(roll.xOf(192) - roll.scrollX + 4, 34));
        check(std::all_of(notes().begin(), notes().end(), [](const Note& n) { return std::abs(n.velocity - 0.5f) < 0.03f; }), "a quick mouse leaves no note out in the velocity lane");
        // The third and the fourth thing it shows: pan and tuning, with a middle
        const auto spot = [&](int i, double y) { return QPointF(roll.xOf(i * 96) - roll.scrollX + 2, y); };
        click(lane, QPointF(30, 47));
        drag(lane, spot(0, 38), spot(0, 0));
        drag(lane, spot(1, 38), spot(1, 57));
        click(lane, QPointF(30, 65));
        drag(lane, spot(2, 38), spot(2, 19));
        check(notes()[0].pan == 1.f && std::abs(notes()[1].pan + 0.5f) < 0.03f && std::abs(notes()[2].fine - 50) < 2 && notes()[2].pan == 0.f, "each note gets its pan and its tuning in the lane");
        send(lane, QEvent::MouseButtonPress, spot(2, 5), Qt::RightButton, Qt::NoModifier);
        send(lane, QEvent::MouseButtonRelease, spot(2, 5), Qt::RightButton, Qt::NoModifier);
        check(notes()[2].fine == 0.f, "a right click puts it back in tune");
    }
    // Live: a grid of clips to launch
    {
        a.newProject(QStringLiteral("halfstar.lofi"));
        QQuickWindow window;
        LiveView view(window.contentItem());
        view.setSize(QSizeF(1600, 900));
        check(!view.empty() && view.rows() >= 1 && view.columns() >= 3, "the clips of a song are shown in a grid");
        auto& e = a.engine();
        int column = 0;
        while (column < view.columns() && !view.clip(0, column)) ++column;
        click(view, view.cell(0, column).center());
        check(e.isLive() && e.launched().size() == 1 && e.launched().begin()->second.next == view.clip(0, column), "a click launches a clip");
        std::vector<float> out(2 * 4096);
        e.audioCallback(out.data(), 4096);
        check(e.launched().begin()->second.clip == view.clip(0, column), "it plays");
        click(view, QPointF(20, view.cell(0, 0).center().y()));
        check(int(e.launched().size()) >= view.columns() - 1, "a click on a scene launches its row");
        QImage picture(1600, 900, QImage::Format_ARGB32_Premultiplied);
        { QPainter p(&picture); view.paint(&p); }
        view.keep();
        check(!e.isLive() && a.canUndo(), "what was played is kept");
    }
    // Parts of a sound that are moved by hand
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        int id;
        {
            auto g = p.lock();
            p.clips.clear();
            p.tracks.clear();
            Clip c;
            c.id = id = p.newId();
            c.type = ClipType::Audio;
            c.track = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Guitar")).id;
            c.length = 2 * TICKS_PER_BAR;
            c.sourceBpm = 120;
            c.audioPath = QStringLiteral("guitar.wav");
            p.clips.push_back(c);
        }
        a.notifyChanged(true);
        a.commit(QStringLiteral("clip"));
        QQuickWindow window;
        ArrangementView song(window.contentItem());
        song.setSize(QSizeF(1500, 400));
        song.pxPerTick = 1.5;
        song.setSnapChoice(TICKS_PER_STEP);
        a.selectClip(id);
        const auto at = [&](double tick, bool handle) { return QPointF(song.xOf(tick) - song.scrollX, ArrangementView::RULER_H + (handle ? song.laneH() - 5 : song.laneH() / 2)); };
        const auto twice = [&](QPointF pos) { click(song, pos); send(song, QEvent::MouseButtonDblClick, pos, Qt::LeftButton, Qt::NoModifier); send(song, QEvent::MouseButtonRelease, pos, Qt::LeftButton, Qt::NoModifier); };
        const auto points = [&]() -> const std::vector<WarpPoint>& { return p.clip(id)->warp; };
        twice(at(200, false));
        twice(at(400, false));
        check(points().size() == 2 && points()[0].tick == 200 && std::abs(points()[0].in - 200 * 60.0 / (PPQ * 120)) < 1e-6, "a double-click on a sound holds a moment");
        const double held = points()[0].in;
        drag(song, at(200, true), at(214, true));
        check(points()[0].tick == 216 && points()[0].in == held && p.clip(id)->start == 0, "it is dragged to the grid, and the clip stays");
        drag(song, at(216, true), at(221, true), Qt::AltModifier);
        check(points()[0].tick == 221 && p.clips.size() == 1, "Alt: off the grid, and no copy");
        a.undo();
        check(points()[0].tick == 216, "undo");
        twice(at(216, true));
        check(points().size() == 1 && points()[0].tick == 400, "a double-click on the handle lets it go");
    }
    // The notes of a voice, moved with the mouse
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("voice.wav"));
        {
            // Three notes: A3, a C4 that is a third of a semitone low, E4
            std::vector<float> x(3 * 48000, 0.f);
            double phase = 0;
            for (size_t i = 0; i < x.size(); ++i) {
                const double t = double(i) / 48000, in = std::fmod(t, 1.0), key = t < 1 ? 57 : t < 2 ? 59.67 : 64;
                phase += 440 * std::pow(2.0, (key - 69) / 12) / 48000;
                const double g = in < 0.1 || in > 0.9 ? 0 : std::min({ 1.0, (in - 0.1) / 0.03, (0.9 - in) / 0.05 });
                for (int h = 1; h < 8; ++h) x[i] += float(0.15 * g * std::sin(2 * M_PI * phase * h) / h);
            }
            SampleCache::writeWav(file, x.data(), x.data(), int(x.size()), 48000);
        }
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        int id;
        {
            auto g = p.lock();
            p.clips.clear();
            p.tracks.clear();
            Clip c;
            c.id = id = p.newId();
            c.type = ClipType::Audio;
            c.track = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Voice")).id;
            c.length = 6 * PPQ;
            c.sourceBpm = p.bpm = 120;
            c.audioPath = file;
            p.clips.push_back(c);
        }
        a.notifyChanged(true);
        a.commit(QStringLiteral("clip"));
        QQuickWindow window;
        VoiceView view(window.contentItem());
        view.setSize(QSizeF(1200, 700));
        a.selectClip(id);
        view.wait();
        check(view.notes().size() == 3 && std::abs(view.notes()[1].pitch - 59.67f) < 0.1f, "the notes of a recording are shown");
        const auto at = [&](int i) { const VoiceNote& n = view.notes()[size_t(i)]; return QPointF(view.xOf(view.tickOf((n.from + n.to) / 2)) - view.scrollX, view.yOf(n.target) - view.scrollY); };
        const double key = view.yOf(60) - view.yOf(61);
        drag(view, at(1), at(1) - QPointF(0, 2 * key));
        const auto& stored = p.clip(id)->voice;
        check(stored.size() == 3 && stored[1].target == 62 && stored[1].pitch < 60 && !stored[0].moved(), "a note is dragged, from key to key");
        const SamplePtr heard = SampleCache::instance().stretched(file, 1, 0, &stored);
        const auto now = voice::contour(heard->left, heard->sampleRate);
        check(std::abs(now.at(1.5) - 62) < 0.1f && std::abs(now.at(0.5) - 57) < 0.1f, "and heard there");
        a.undo();
        check(p.clip(id)->voice.empty() && !view.moved(), "undo gives it back");
        view.selection.clear();
        view.toKeys(1);
        check(p.clip(id)->voice[1].target == 60 && p.clip(id)->voice[2].target == 64, "all of them go to the keys");
        Project saved;
        check(saved.fromJson(p.toJson()) && saved.clips[0].voice.size() == 3 && saved.clips[0].voice[1].target == 60, "they are saved");
        view.asSung();
        check(p.clip(id)->voice.empty(), "as it was sung: nothing is kept");
        {
            VoiceView late(window.contentItem());       // heard before its tab is on the screen
            late.wait();
            late.setSize(QSizeF(900, 400));
            const double y = late.yOf(late.notes()[1].target) - late.scrollY;
            check(y > VoiceView::RULER_H && y < 400, "the notes are in sight when the tab is opened later");
        }
    }
    // Other time signatures
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        int drum, melody;
        {
            auto g = p.lock();
            p.clips.clear();
            p.patterns.clear();
            p.loopStart = 2 * TICKS_PER_BAR;
            p.loopEnd = 4 * TICKS_PER_BAR;
            drum = p.tracks.front().id;
            melody = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Tune")).id;
            p.addNoteClip(drum, 2 * TICKS_PER_BAR, 2 * TICKS_PER_BAR, TICKS_PER_BAR);
            Note n;
            p.pattern(p.addNoteClip(melody, 2 * TICKS_PER_BAR, TICKS_PER_BAR).patternId)->notes = { n };
        }
        a.notifyChanged(true);
        a.commit(QStringLiteral("test"));
        { auto g = p.lock(); section::setMeter(p, { 3, 4 }); }
        a.notifyChanged(false);
        a.commit(QStringLiteral("3/4"));
        check(p.loopStart == 2 * 288 && p.loopEnd == 4 * 288 && section::text(p) == QStringLiteral("Bars 3 – 4"), "3/4: the section keeps its bars");
        check(p.clips[0].start == 2 * 288 && p.clips[0].length == 2 * 288 && p.pattern(p.clips[0].patternId)->length == 288, "an empty clip follows");
        check(p.clips[1].start == 2 * TICKS_PER_BAR && p.clips[1].length == TICKS_PER_BAR, "one with notes stays where it is");
        QQuickWindow window;
        SequencerView view(window.contentItem());
        view.setSize(QSizeF(1200, 500));
        check(view.steps() == 24 && view.stepX(12) - view.stepX(11) > view.stepX(8) - view.stepX(7), "the Sequencer has twelve steps to a bar");
        ArrangementView song(window.contentItem());
        song.setSize(QSizeF(1200, 800));
        check(song.snap(300) == 288, "clips stick to the bars of the song");
        Project back;
        check(back.fromJson(p.toJson()) && back.meter == TimeSignature { 3, 4 }, "the time signature is saved");
        Pattern beat;
        beat.length = 2 * 288;
        arranging::writeSteps(beat, QStringLiteral("X...x...o...x..x"), 0, 288);
        check(beat.notes.size() == 6 && beat.notes[3].start == 288 && beat.notes[3].velocity > 0.9f, "a groove begins again with each bar");
        a.undo();
        check(p.meter == TimeSignature {} && p.loopEnd == 4 * TICKS_PER_BAR, "undo");
        using noteedits::fromFour;
        Note whole, last;
        whole.length = 384;
        last.start = 360;
        last.length = 24;
        const auto three = fromFour({ whole, last }, 288), five = fromFour({ whole, last }, 480);
        check(three.size() == 1 && three[0].length == 288 && five.size() == 2 && five[0].length == 480, "music written in 4/4 fits other bars");
    }
    // Names of chords
    {
        using noteedits::chordName;
        check(chordName({ 60, 64, 67 }) == "C" && chordName({ 57, 60, 64, 67 }) == "Am7" && chordName({ 64, 67, 72 }) == "C/E" && chordName({ 62, 65, 69, 72, 76 }) == "Dm9"
              && chordName({ 55, 59, 62, 65 }) == "G7" && chordName({ 59, 62, 65 }) == "Bdim" && chordName({ 60, 67 }).isEmpty() && chordName({}).isEmpty(), "chords have their names");
        std::vector<Note> list;
        for (const auto& [start, k] : { std::pair(0, 60), { 3, 64 }, { 6, 67 }, { 96, 57 }, { 96, 60 }, { 96, 64 } }) { Note n; n.start = start; n.length = 96 - start % 96; n.key = k; list.push_back(n); }
        const auto spans = noteedits::chords(list, 192);
        check(spans.size() == 2 && spans[0].name == "C" && spans[1].name == "Am" && spans[1].start == 96, "strummed chords too");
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

    // Menus have round corners, with nothing behind them
    {
        QMenu menu;
        QMenu* more = menu.addMenu(QStringLiteral("More"));
        more->addAction(QStringLiteral("One"));
        menu.addAction(QStringLiteral("Two"));
        bool ok = true;
        for (QMenu* m : { &menu, more }) {
            m->popup(QPoint(20, 20));
            const QImage shot = m->grab().toImage();
            ok &= m->isVisible() && shot.pixelColor(0, 0).alpha() == 0 && shot.pixelColor(shot.width() - 1, shot.height() - 1).alpha() == 0 && shot.pixelColor(shot.width() / 2, 3).alpha() == 255;
            m->close();
        }
        check(ok, "the corners of menus are transparent");
    }

    // Groups of tracks
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        int t[5];
        {
            auto g = p.lock();
            p.clear();
            for (int i = 0; i < 5; ++i) t[i] = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("T%1").arg(i)).id;
        }
        a.notifyChanged(true);
        a.commit(QStringLiteral("test"));
        const auto order = [&] { QString s; for (const auto& x : p.tracks) s += x.group ? QStringLiteral("G") : x.name.mid(1); return s; };
        int drums;
        { auto g = p.lock(); drums = groups::create(p, { t[1], t[3] }, QStringLiteral("Drums")); }
        check(order() == QStringLiteral("0G1324") && groups::groupOf(p, t[3]) == drums && groups::members(p, drums).size() == 2, "tracks are grouped where the first one was");
        moveTrack(t[4], t[3]);
        check(order() == QStringLiteral("0G1432") && groups::groupOf(p, t[4]) == drums, "a track dragged between those of a group joins it");
        moveTrack(t[4], 0);
        check(order() == QStringLiteral("0G1324") && !groups::groupOf(p, t[4]) && p.track(t[4])->output == MASTER_ID, "and leaves it when it is dragged out");
        moveTrack(drums, 0);
        check(order() == QStringLiteral("024G13"), "a group takes its tracks along");
        int inner;
        { auto g = p.lock(); inner = groups::create(p, { t[3] }, QStringLiteral("Hats")); groups::join(p, drums, inner); }
        check(groups::parents(p, t[3]) == std::vector<int>({ drums, inner }) && !groups::groupOf(p, drums), "a group can be in a group, not in itself");
        {
            // By way of a bus that is no group
            Project q;
            q.clear();
            const int bus = q.addTrack(TrackKind::Bus, InstrumentType::Sampler, QStringLiteral("Bus")).id, member = q.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Voice")).id;
            const int group = groups::create(q, { member }, QStringLiteral("Voices"));
            q.track(group)->output = bus;
            groups::join(q, bus, group);
            check(q.track(bus)->output == MASTER_ID, "nor hold the bus it goes through");
        }
        foldGroup(drums, true);
        check(groups::hidden(p, t[3]) && groups::hidden(p, inner) && !groups::hidden(p, drums), "a folded group hides all it contains");
        QQuickWindow window;
        ArrangementView view(window.contentItem());
        view.setSize(QSizeF(1200, 800));
        check(view.rows().size() == 4, "the Arrangement shows its name only");
        click(view, QPointF(12, view.rows().back().y + 10));
        check(view.rows().size() == 7 && !p.track(drums)->folded, "a click on its arrow opens it");
        moveTrack(t[0], 0);
        check(!groups::groupOf(p, t[0]), "the end of the list is out of the group");
        Project saved;
        saved.fromJson(p.toJson());
        check(saved.toJson() == p.toJson() && saved.track(drums)->group, "groups are saved");
        {
            auto g = p.lock();
            const int bus = p.addTrack(TrackKind::Bus, InstrumentType::Sampler, QStringLiteral("Room")).id;
            p.track(drums)->sends.push_back({ bus, 0.3f });
            groups::join(p, bus, drums);
            check(p.leadsTo(drums, bus) && !p.leadsTo(bus, drums) && !groups::groupOf(p, bus), "a bus that hears a group does not go into it: the sound would go round in circles");
            p.removeTrack(bus);
        }
        { auto g = p.lock(); groups::dissolve(p, drums); }
        check(!p.track(drums) && p.track(inner)->output == MASTER_ID && p.tracks.size() == 6, "ungrouping keeps the tracks");
    }

    // The history: any step, back and forth
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        const int first = a.historyIndex();
        for (int i = 1; i <= 5; ++i) {
            { auto g = p.lock(); p.bpm = 100 + i; }
            a.commit(QStringLiteral("Step %1").arg(i));
        }
        a.goTo(first + 2);
        check(p.bpm == 102 && a.historyIndex() == first + 2 && a.history().size() == first + 6 && a.canRedo(), "going back several steps at once");
        a.goTo(first + 4);
        a.undo();
        check(p.bpm == 103, "forth again, and undo goes on from there");
        a.goTo(-3);
        a.goTo(99);
        check(p.bpm == 105 && !a.canRedo(), "never out of the list");
        a.goTo(first + 1);
        { auto g = p.lock(); p.bpm = 140; }
        a.commit(QStringLiteral("Other way"));
        check(a.history().size() == first + 3 && a.history().last() == QStringLiteral("Other way"), "a new edit replaces what was undone");
    }

    // An LFO drawn by hand
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        int id;
        {
            auto g = p.lock();
            id = modulation::addLfo(p, QStringLiteral("tr/%1/vol").arg(p.tracks.front().id));
        }
        a.commit(QStringLiteral("test"));
        QQuickWindow window;
        LfoItem graph(window.contentItem());
        graph.setSize(QSizeF(334, 114));        // 320 x 100 inside: 20 pixels for a step
        graph.setLfo(id);
        const auto points = [&] { return p.lfos.front().points; };
        drag(graph, QPointF(60, 30), QPointF(90, 60));
        check(points().empty(), "a shape that is not drawn by hand does not change");
        graph.useShape({ { 0, 0.f }, { Lfo::SPAN, 1.f } });
        check(graph.drawn() && points().size() == 2, "a ready-made movement can be changed");
        drag(graph, QPointF(7 + 82, 7 + 21), QPointF(7 + 118, 7 + 41));
        check(points().size() == 3 && points()[1].tick == 360 && std::abs(points()[1].value - 0.59f) < 0.011f, "a click adds a point that is dragged, on the grid");
        drag(graph, graph.pointOf(points()[1]), QPointF(-100, 7 + 100));
        check(points()[1].tick == 0 && points()[1].value == 0.f, "a point stays between its neighbours");
        a.undo();
        graph.setLfo(0);
        graph.setLfo(id);
        AutoPoint middle { 180, automation::valueAt(points(), 180) };
        drag(graph, graph.pointOf(middle), graph.pointOf(middle) + QPointF(0, 15));
        check(points()[0].curve > 0.05f, "a line is bent by its middle");
        send(graph, QEvent::MouseButtonDblClick, graph.pointOf(points()[1]), Qt::LeftButton, Qt::NoModifier);
        check(points().size() == 2, "a double-click removes a point");
        send(graph, QEvent::MouseButtonDblClick, graph.pointOf(points()[0]), Qt::LeftButton, Qt::NoModifier);
        check(points().size() == 2, "but never the ends");
    }

    // Graphs of the effects, in the Mixer
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        const int track = p.tracks.front().id;
        const auto add = [&](const QString& name) {
            EffectSlot e;
            {
                auto g = p.lock();
                e.uid = p.newId();
                e.type = effectForFeature(QStringLiteral("effect:") + name);
                e.params = defaultValues(effectParams(e.type));
                p.track(track)->effects = { e };
                ++p.structureVersion;
            }
            a.notifyChanged(true);
            a.commit(QStringLiteral("test"));
            return e;
        };
        const auto now = [&] { return p.track(track)->effects.front().params; };
        QQuickWindow window;
        const auto show = [&](EffectGraphItem& graph, const EffectSlot& e) {
            graph.setSize(QSizeF(376, 210));
            graph.setPrefix(QStringLiteral("fx/%1/%2/").arg(track).arg(e.uid));
            graph.setEffectType(int(e.type));
        };
        {
            EffectGraphItem graph(window.contentItem());
            show(graph, add(QStringLiteral("EQ")));
            const QPointF mid = graph.pointOf(2);
            drag(graph, mid, mid + QPointF(60, -40));
            const QPointF moved = graph.pointOf(2) - mid;
            check(now()[EqP::MidGain] > 3.f && now()[EqP::MidFreq] > 1500.f && std::abs(moved.x() - 60) < 1 && std::abs(moved.y() + 40) < 1, "a point of the EQ follows the mouse");
            drag(graph, graph.pointOf(2), graph.pointOf(2) + QPointF(-60, 30), Qt::ShiftModifier);
            check(now()[EqP::MidFreq] > 1500.f && std::abs((graph.pointOf(2) - mid).y() + 10) < 1, "Shift keeps the frequency");
            a.undo();
            a.undo();
            check(now()[EqP::MidGain] == 0.f && std::abs(now()[EqP::MidFreq] - 1000.f) < 0.5f, "and each move is undone");
        }
        if (const auto type = effectForFeature(QStringLiteral("effect:Parametric EQ")); !effectParams(type).empty()) {
            EffectGraphItem graph(window.contentItem());
            show(graph, add(QStringLiteral("Parametric EQ")));
            const QPointF at(250, 40);
            send(graph, QEvent::MouseButtonDblClick, at, Qt::LeftButton, Qt::NoModifier);
            check(graph.band() == 4 && (graph.pointOf(4) - at).manhattanLength() < 1 && graph.hiddenGroups().size() == 7, "a double-click adds a band where it is");
            for (int i = 0; i < 3; ++i) graph.addBand();
            check(!graph.canAdd(), "eight bands at most");
        }
        {
            EffectGraphItem graph(window.contentItem());
            show(graph, add(QStringLiteral("Compressor")));
            drag(graph, graph.pointOf(0), graph.pointOf(0) - QPointF(40, 0));
            check(now()[CompP::Threshold] < -25.f, "the threshold is dragged on the curve");
            drag(graph, graph.pointOf(1), QPointF(graph.pointOf(1).x(), graph.pointOf(0).y()));
            check(now()[CompP::Ratio] > 19.f, "flat is the highest ratio");
        }
        {
            EffectGraphItem graph(window.contentItem());
            show(graph, add(QStringLiteral("Filter")));
            const QPointF at = graph.pointOf(0);
            drag(graph, at, QPointF(200, at.y() - 30));
            check(std::abs(graph.pointOf(0).x() - 200) < 1 && std::abs(graph.pointOf(0).y() - at.y() + 30) < 1 && now()[2] > 0.5f, "the filter is dragged: frequency and resonance");
        }
        {
            EffectGraphItem graph(window.contentItem());
            show(graph, add(QStringLiteral("Multiband")));
            const auto values = now();
            drag(graph, graph.pointOf(1), graph.pointOf(1) - QPointF(0, 40));
            drag(graph, graph.pointOf(3), graph.pointOf(3) + QPointF(25, 0));
            const auto after = now();
            check(after[4] > 3.f && after[3] == values[3] && after[6] > values[6] && after[7] == values[7], "bands are made louder, and meet elsewhere");
        }
    }
    // A picture measured on the effect comes by itself, and the window can be closed meanwhile
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        const int track = p.tracks.front().id;
        EffectSlot e;
        {
            auto g = p.lock();
            e.uid = p.newId();
            e.type = effectForFeature(QStringLiteral("effect:Delay"));
            e.params = defaultValues(effectParams(e.type));
            p.track(track)->effects = { e };
            ++p.structureVersion;
        }
        a.notifyChanged(true);
        QQuickWindow window;
        bool ok = true;
        for (int turn = 0; turn < 3; ++turn) {
            EffectGraphItem graph(window.contentItem());
            graph.setSize(QSizeF(376, 130));
            graph.setPrefix(QStringLiteral("fx/%1/%2/").arg(track).arg(e.uid));
            graph.setEffectType(int(e.type));
            QElapsedTimer waited;
            waited.start();
            while (!graph.drawn() && waited.elapsed() < (turn == 1 ? 120 : 10000)) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            if (turn != 1) ok &= graph.drawn() && graph.kind() == QStringLiteral("measured");
        }
        check(ok, "the picture of a delay is measured and shown");
    }
    // Length of a row of the Sequencer
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        a.selectTrack(p.tracks.front().id);
        StepGraph graph;
        const int before = graph.length();
        graph.setLength(12);
        const bool shorter = graph.length() == 12;
        graph.extendSection(3);
        const bool extended = p.loopEnd - p.loopStart == 3 * TICKS_PER_BAR;
        a.undo();
        a.undo();
        check(before > 0 && shorter && extended && graph.length() == before, "a row gets its own length, and undo gives it back");
    }
    // The chain of effects of a track
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        const int track = p.tracks.front().id;
        a.selectTrack(track);
        MixerController mixer;
        { auto g = p.lock(); p.track(track)->effects.clear(); }
        std::vector<int> uid;
        for (const char* name : { "EQ", "Compressor", "Reverb" }) uid.push_back(addEffectToTrack(track, QStringLiteral("effect:") + QLatin1String(name)));
        const auto order = [&] { std::vector<int> o; for (const auto& e : p.track(track)->effects) o.push_back(e.uid); return o; };
        mixer.placeEffect(uid[0], 3);
        const bool last = order() == std::vector<int>({ uid[1], uid[2], uid[0] });
        mixer.placeEffect(uid[0], 1);
        const bool middle = order() == std::vector<int>({ uid[1], uid[0], uid[2] });
        mixer.placeEffect(uid[0], 2);
        check(last && middle && order()[1] == uid[0], "an effect is put elsewhere in the chain");
        a.undo();
        check(order() == std::vector<int>({ uid[1], uid[2], uid[0] }), "and back with undo");
        // Those that play notes take the key of the song
        { auto g = p.lock(); p.scaleRoot = 9; p.scale = ScaleType::Dorian; }
        a.commit(QStringLiteral("Key"));
        bool tuned = true;
        for (const char* feature : { "effect:Resonator", "effect:Pitch Correct" }) {
            if (!PluginManager::instance().hasFeature(QLatin1String(feature))) continue;
            const int added = addEffectToTrack(track, QLatin1String(feature));
            for (const auto& e : p.track(track)->effects) {
                if (e.uid != added) continue;
                const auto& infos = effectParams(e.type);
                for (size_t i = 0; i < infos.size(); ++i) {
                    if (infos[i].name == QStringLiteral("Key")) tuned &= infos[i].format(e.params[i]) == QStringLiteral("A");
                    if (infos[i].name == QStringLiteral("Scale")) tuned &= infos[i].format(e.params[i]) == QStringLiteral("Dorian");
                }
            }
            tuned &= added > 0;
            a.undo();
        }
        a.undo();
        check(tuned, "an effect that plays notes takes the key of the song");

        const auto comp = [&]() -> EffectSlot& { return *p.effect(track, uid[1]); };
        comp().params[CompP::Threshold] = -30.f;
        comp().params[CompP::Sidechain] = 2;
        mixer.compareEffect(uid[1]);
        comp().params[CompP::Threshold] = -10.f;
        comp().params[CompP::Sidechain] = 3;
        a.commit(QStringLiteral("test"));
        mixer.compareEffect(uid[1]);
        check(!comp().onB && comp().params[CompP::Threshold] == -30.f && comp().params[CompP::Sidechain] == 3.f, "A and B are two settings of one effect, driven by the same track");
        mixer.compareEffect(uid[1]);
        Project back;
        back.fromJson(p.toJson());
        check(comp().params[CompP::Threshold] == -10.f && back.effect(track, uid[1])->onB && back.effect(track, uid[1])->other == comp().other, "both are saved");
        a.undo();
        check(!comp().onB && comp().params[CompP::Threshold] == -30.f, "undo goes back to the other one");

        {   // an LFO moves it at this moment: what is copied is the setting, not where the LFO is
            auto g = p.lock();
            comp().params[CompP::Threshold] = -12.f;
            p.automated.push_back({ QStringLiteral("fx/%1/%2/%3").arg(track).arg(uid[1]).arg(int(CompP::Threshold)), -30.f, -12.f });
        }
        mixer.copyEffect(uid[1]);
        { auto g = p.lock(); automation::release(p); }
        const int other = p.tracks[1].id;
        const size_t before = p.tracks[1].effects.size();
        a.selectTrack(other);
        mixer.pasteEffect();
        const auto& pasted = p.track(other)->effects;
        check(pasted.size() == before + 1 && pasted.back().uid != uid[1] && pasted.back().params[CompP::Threshold] == -30.f && mixer.currentEffect() == pasted.back().uid, "an effect is copied to another track");
        mixer.resetEffect(pasted.back().uid);
        check(p.track(other)->effects.back().params == defaultValues(effectParams(EffectType::Compressor)), "and reset");
    }
    // The wave of an instrument
    if (const auto type = instrumentForFeature(QStringLiteral("instrument:Wave")); !instrumentParams(type).empty()) {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        int track;
        { auto g = p.lock(); track = p.addTrack(TrackKind::Instrument, type, QStringLiteral("Wave")).id; }
        a.notifyChanged(true);
        a.commit(QStringLiteral("test"));
        QQuickWindow window;
        WaveShapeItem wave(window.contentItem());
        wave.setSize(QSizeF(300, 150));
        wave.setProperty("instrument", int(type));
        wave.setProperty("prefix", QStringLiteral("tr/%1/p/").arg(track));
        wave.setProperty("position", 1);
        drag(wave, QPointF(150, 100), QPointF(150, 70));
        check(std::abs(p.track(track)->params[1] - 0.7f) < 0.01f, "the wave is dragged through its table");
        a.undo();
        check(std::abs(p.track(track)->params[1] - 0.5f) < 1e-6f, "and comes back with undo");
    }
    // Small things of the Sequencer and of the Arrangement
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        int first, second, pattern;
        {
            auto g = p.lock();
            p.clips.clear();
            p.patterns.clear();
            p.loopStart = TICKS_PER_BAR;
            p.loopEnd = 2 * TICKS_PER_BAR;
            first = p.tracks[0].id;
            second = p.tracks[1].id;
            const Clip c = p.addNoteClip(first, 0, 4 * TICKS_PER_BAR);      // four bars, only the second one is on the screen
            pattern = c.patternId;
            for (int bar = 0; bar < 4; ++bar) { Note n; n.start = bar * TICKS_PER_BAR + TICKS_PER_STEP; n.length = TICKS_PER_STEP; p.pattern(pattern)->notes.push_back(n); }
            p.addNoteClip(second, TICKS_PER_BAR, TICKS_PER_BAR);
        }
        a.notifyChanged(true);
        a.commit(QStringLiteral("test"));
        QQuickWindow window;
        SequencerView view(window.contentItem());
        view.setSize(QSizeF(1200, 500));
        view.clearSection();
        std::vector<int> left;
        for (const Note& n : p.pattern(pattern)->notes) left.push_back(n.start / TICKS_PER_BAR);
        check(left == std::vector<int> { 0, 2, 3 }, "Clear the section leaves the other bars of a long pattern");
        a.undo();
        check(p.pattern(pattern)->notes.size() == 4, "undo brings them back");
        // Painting with a mouse that jumps
        const auto cell = [&](int step, int row) { return QPointF(view.stepX(step) + 4, SequencerView::RULER_H + row * view.rowHeight + 10); };
        send(view, QEvent::MouseButtonPress, cell(0, 1), Qt::LeftButton, Qt::NoModifier);
        send(view, QEvent::MouseMove, cell(8, 1), Qt::NoButton, Qt::NoModifier);
        send(view, QEvent::MouseButtonRelease, cell(8, 1), Qt::LeftButton, Qt::NoModifier);
        const Clip* c = p.noteClipAt(second, TICKS_PER_BAR);
        check(c && p.pattern(c->patternId)->notes.size() == 9, "a quick drag paints every step on its way");
        // The wheel: one step of the history
        const int steps = int(a.history().size());
        for (int i = 0; i < 4; ++i) {
            const QPointF at = cell(2, 1);
            QWheelEvent w(at, at, {}, { 0, -120 }, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(&view, &w);
        }
        const auto soft = [&] { int n = 0; for (const Note& x : p.pattern(p.noteClipAt(second, TICKS_PER_BAR)->patternId)->notes) n += x.velocity < 0.65f; return n; };
        const bool lower = soft() == 1;
        a.undo();
        check(lower && int(a.history().size()) == steps + 1 && soft() == 0, "the notches of the wheel are undone at once");
        // Timing: late is down, and the step stays where it is in the grid
        {
            StepGraph graph(window.contentItem());
            graph.setSize(QSizeF(1200, 126));
            graph.setView(&view);
            const int before = graph.mode();
            a.selectTrack(second);
            graph.setMode(4);
            const auto step = [&](int s) { Note n; n.start = -1000; view.readStep(second, s, &n); return n.start; };
            const int was = step(3);
            drag(graph, QPointF(view.stepX(3) + 4, 63), QPointF(view.stepX(3) + 4, 119));
            check(was == 3 * TICKS_PER_STEP && step(3) == was + steps::MOST_OFF, "a step is played late, and stays on its step");
            drag(graph, QPointF(view.stepX(3) + 4, 63), QPointF(view.stepX(3) + 4, 9));
            check(step(3) == was - steps::MOST_OFF, "or early");
            drag(graph, QPointF(view.stepX(0) + 4, 63), QPointF(view.stepX(0) + 4, 9));
            check(step(0) == 0, "but not before the first one");
            a.undo();       // the drag on the first step changed nothing
            a.undo();
            check(step(3) == was, "and back on the grid with undo");
            graph.setMode(5);
            const auto turn = [&] { Note n; view.readStep(second, 3, &n); return turns::shortName(n.every, n.turn); };
            drag(graph, QPointF(view.stepX(3) + 4, 20), QPointF(view.stepX(3) + 4, 119));
            const QString last = turn();
            send(graph, QEvent::MouseButtonPress, QPointF(view.stepX(3) + 4, 60), Qt::RightButton, Qt::NoModifier);
            send(graph, QEvent::MouseButtonRelease, QPointF(view.stepX(3) + 4, 60), Qt::RightButton, Qt::NoModifier);
            check(last == QStringLiteral("8:8") && turn().isEmpty(), "a step waits for its turn, and a right click gives it back");
            a.undo();
            a.undo();
            graph.setMode(2);
            const auto rolls = [&] { int n = 0; for (int s = 0; s < 16; ++s) { Note x; n += view.readStep(second, s, &x) && x.roll > 1; } return n; };
            const auto hits = [&] { int n = 0; for (int s = 0; s < 16; ++s) { Note x; n += view.readStep(second, s, &x); } return n; };
            drag(graph, QPointF(view.stepX(0) + 4, 20), QPointF(view.stepX(15) + 4, 20));
            check(hits() > 1 && rolls() == hits(), "a quick mouse leaves no step out under the sequencer");
            a.undo();
            graph.setMode(before);
        }
        // Mute, twice in a hurry
        int opened = 0;
        const auto heard = QObject::connect(&a, &App::instrumentRequested, [&] { ++opened; });
        send(view, QEvent::MouseButtonDblClick, QPointF(26, SequencerView::RULER_H + 15), Qt::LeftButton, Qt::NoModifier);
        const int byMute = opened;
        send(view, QEvent::MouseButtonDblClick, QPointF(100, SequencerView::RULER_H + 15), Qt::LeftButton, Qt::NoModifier);
        check(!byMute && opened == 1, "a double click on Mute does not open the instrument, one on the name does");
        QObject::disconnect(heard);
    }
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        int one, two;
        {
            auto g = p.lock();
            p.clips.clear();
            p.patterns.clear();
            one = p.addNoteClip(p.tracks[0].id, 0, TICKS_PER_BAR).id;
            two = p.addNoteClip(p.tracks[1].id, 0, TICKS_PER_BAR).id;
            p.addNoteClip(p.tracks[1].id, 60 * TICKS_PER_BAR, TICKS_PER_BAR);
        }
        a.notifyChanged(true);
        a.commit(QStringLiteral("test"));
        QQuickWindow window;
        ArrangementView view(window.contentItem());
        view.setSize(QSizeF(900, 600));
        const auto on = [&](int row, double tick) { return QPointF(view.xOf(tick) - view.scrollX, view.rows()[size_t(row)].y + view.rows()[size_t(row)].h / 2 - view.scrollY); };
        a.selectClips({ one, two }, one);
        const int steps = int(a.history().size());
        click(view, on(0, TICKS_PER_BAR / 2.0));
        check(a.selectedClips() == std::set<int> { one } && int(a.history().size()) == steps, "a click on one of several clips keeps only this one");
        // Held past the edge, the view follows
        send(view, QEvent::MouseButtonPress, on(0, TICKS_PER_BAR / 2.0), Qt::LeftButton, Qt::NoModifier);
        send(view, QEvent::MouseMove, QPointF(960, on(0, 0).y()), Qt::NoButton, Qt::NoModifier);
        const int before = p.clip(one)->start;
        QElapsedTimer t;
        t.start();
        while (view.scrollX < 300 && t.elapsed() < 5000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        check(view.scrollX >= 300 && p.clip(one)->start > before, "a clip held past the edge makes the view scroll, and goes with it");
        send(view, QEvent::MouseButtonRelease, QPointF(960, on(0, 0).y()), Qt::LeftButton, Qt::NoModifier);
        const int stopped = view.scrollX;
        t.restart();
        while (t.elapsed() < 120) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        check(view.scrollX == stopped, "until it is let go");
        // One click in the loop band is in the history
        view.setScrollX(0);
        click(view, QPointF(view.xOf(3 * TICKS_PER_BAR + 10), ArrangementView::RULER_H - 4));
        const bool looped = p.loopStart == 3 * TICKS_PER_BAR && p.loopEnd == 4 * TICKS_PER_BAR;
        a.undo();
        check(looped && p.loopStart != 3 * TICKS_PER_BAR, "a click on the loop is undone");
    }
    // Stretching a clip by its edge, and moving what is inside
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        QTemporaryDir dir;
        std::vector<float> x(48000 * 8);
        for (size_t i = 0; i < x.size(); ++i) x[i] = 0.3f * float(std::sin(double(i) * 0.05));
        const QString file = dir.filePath(QStringLiteral("hum.wav"));
        SampleCache::writeWav(file, x.data(), x.data(), int(x.size()), 48000, 16);
        int notes, linked, sound;
        {
            auto g = p.lock();
            p.clips.clear();
            p.bpm = 120;
            const int first = p.tracks[0].id, voice = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Hum")).id;
            notes = p.addNoteClip(first, 0, 2 * TICKS_PER_BAR, 2 * TICKS_PER_BAR).id;
            Note n;
            n.start = TICKS_PER_BAR;
            n.length = PPQ;
            p.pattern(p.clip(notes)->patternId)->notes = { n };
            linked = p.duplicateClip(notes, 8 * TICKS_PER_BAR).id;
            Clip c;
            c.id = sound = p.newId();
            c.type = ClipType::Audio;
            c.track = voice;
            c.audioPath = file;
            c.length = 2 * TICKS_PER_BAR;
            c.offset = PPQ;
            c.tempoSync = false;
            c.fadeIn = 24;
            p.clips.push_back(c);
        }
        a.notifyChanged(true);
        a.commit(QStringLiteral("test"));
        QQuickWindow window;
        ArrangementView view(window.contentItem());
        view.setSize(QSizeF(1200, 800));
        const auto rowOf = [&](int clip) { const int track = p.clip(clip)->track; for (const auto& r : view.rows()) if (r.track == track) return r.y + r.h / 2.0; return 0.0; };
        const auto edge = [&](int clip, bool right) { const Clip& c = *p.clip(clip); return QPointF(view.xOf(c.start + (right ? c.length : 0)) + (right ? -2 : 2), rowOf(clip)); };
        const auto pull = [&](int clip, bool right, int ticks) { const QPointF from = edge(clip, right); drag(view, from, from + QPointF(ticks * view.pxPerTick, 0), Qt::AltModifier); };
        pull(notes, true, 2 * TICKS_PER_BAR);
        const auto& made = p.pattern(p.clip(notes)->patternId)->notes;
        check(p.clip(notes)->length == 4 * TICKS_PER_BAR && made.size() == 1 && made[0].start == 2 * TICKS_PER_BAR && made[0].length == 2 * PPQ, "Alt on the edge of a clip stretches its notes");
        check(p.pattern(p.clip(linked)->patternId)->notes[0].start == TICKS_PER_BAR, "not those of its copies");
        a.undo();
        check(p.clip(notes)->length == 2 * TICKS_PER_BAR && p.clip(notes)->patternId == p.clip(linked)->patternId, "undo: they are linked again");
        pull(sound, true, -TICKS_PER_BAR);
        const Clip fast = *p.clip(sound);
        check(fast.length == TICKS_PER_BAR && fast.tempoSync && std::abs(fast.sourceBpm - 60) < 0.01 && fast.offset == PPQ / 2 && fast.fadeIn == 12, "a sound is played twice as fast, from the same moment");
        pull(sound, true, TICKS_PER_BAR);
        check(p.clip(sound)->length == 2 * TICKS_PER_BAR && std::abs(p.clip(sound)->sourceBpm - 120) < 0.01 && p.clip(sound)->offset == PPQ, "and as before");
        { auto g = p.lock(); p.clip(sound)->start = 4 * TICKS_PER_BAR; }
        a.notifyChanged(true);
        pull(sound, false, -2 * TICKS_PER_BAR);
        check(p.clip(sound)->start == 2 * TICKS_PER_BAR && p.clip(sound)->length == 4 * TICKS_PER_BAR, "from the other edge, its end stays where it is");
        a.undo();
        const auto inside = [&](int clip, int ticks) { const QPointF from = edge(clip, false) + QPointF(40, 0); drag(view, from, from + QPointF(ticks * view.pxPerTick, 0), Qt::ControlModifier | Qt::AltModifier); };
        const Clip before = *p.clip(sound);
        const size_t count = p.clips.size();
        inside(sound, -TICKS_PER_BAR);
        const int moved = p.clip(sound)->offset;
        check(std::abs(moved - before.offset - TICKS_PER_BAR) < 10 && p.clip(sound)->start == before.start && p.clip(sound)->length == before.length && p.clips.size() == count, "Ctrl and Alt: what is inside a clip moves, the clip does not");
        inside(sound, 6 * TICKS_PER_BAR);
        check(p.clip(sound)->offset == 0, "not before the beginning of the sound");
        inside(sound, -20 * TICKS_PER_BAR);
        check(p.clip(sound)->offset == 4 * TICKS_PER_BAR - before.length, "nor after its end");
        inside(notes, TICKS_PER_BAR);
        check(p.clip(notes)->offset == TICKS_PER_BAR && p.clip(notes)->patternId == p.clip(linked)->patternId, "the notes go round, and stay linked");
    }
    // Getting around a big song
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        int first, second, one, two, three, other;
        {
            auto g = p.lock();
            p.clips.clear();
            p.markers = { { 0, QStringLiteral("Intro") }, { 8 * TICKS_PER_BAR, QStringLiteral("Verse") }, { 16 * TICKS_PER_BAR, QStringLiteral("Drop") } };
            first = p.tracks[0].id;
            second = p.tracks[1].id;
            one = p.addNoteClip(first, 8 * TICKS_PER_BAR, 2 * TICKS_PER_BAR).id;
            two = p.addNoteClip(first, 12 * TICKS_PER_BAR, 4 * TICKS_PER_BAR).id;
            three = p.addNoteClip(first, 20 * TICKS_PER_BAR, 4 * TICKS_PER_BAR).id;
            other = p.addNoteClip(second, 12 * TICKS_PER_BAR, 2 * TICKS_PER_BAR).id;
        }
        a.notifyChanged(true);
        a.commit(QStringLiteral("test"));
        Studio studio;
        QQuickWindow window;
        ArrangementView view(window.contentItem());
        view.setSize(QSizeF(1200, 600));
        const auto at = [&] { return int(std::lround(a.engine().positionTicks() / TICKS_PER_BAR)); };
        std::vector<int> places;
        studio.goTo(QStringLiteral("start"));
        for (const char* way : { "next", "next", "next", "next", "previous", "previous", "start", "end" }) { studio.goTo(QString::fromLatin1(way)); places.push_back(at()); }
        check(places == std::vector<int> { 8, 16, 24, 24, 16, 8, 0, 24 } && studio.status().contains(QStringLiteral("ar 25")), "from one part of the song to the next, and back");
        a.selectClips({ one, two }, one);
        studio.loopSelection();
        check(p.loopStart == 8 * TICKS_PER_BAR && p.loopEnd == 16 * TICKS_PER_BAR && p.looping, "the selected clips are looped");
        const double usual = view.pxPerTick;
        const int wasAt = view.scrollX;
        view.zoomToSelection();
        const double left = view.xOf(8 * TICKS_PER_BAR) - view.scrollX, right = view.xOf(16 * TICKS_PER_BAR) - view.scrollX;
        check(view.pxPerTick > usual && left > ArrangementView::HEADER_W && left < ArrangementView::HEADER_W + 60 && right > 1100 && right <= 1200, "they fill the view");
        view.zoomToSelection();
        check(std::abs(view.pxPerTick - usual) < 1e-9 && view.scrollX == wasAt, "and back");
        a.selectClip(two);
        view.deleteAndClose();
        check(!p.clip(two) && p.clip(three)->start == 16 * TICKS_PER_BAR && p.clip(one)->start == 8 * TICKS_PER_BAR && p.clip(other)->start == 12 * TICKS_PER_BAR, "a clip is deleted, and what follows on its track takes its place");
        a.undo();
        check(p.clip(two) && p.clip(three)->start == 20 * TICKS_PER_BAR, "in one step of the history");
        toggleSolo(first, false);
        toggleSolo(second, false);
        const bool both = p.track(first)->solo && p.track(second)->solo;
        toggleSolo(second, true);
        const bool alone = !p.track(first)->solo && p.track(second)->solo;
        toggleSolo(second, true);
        const bool none = !p.track(second)->solo;
        { auto g = p.lock(); p.track(first)->muted = p.track(second)->solo = true; }
        studio.clearMutes();
        check(both && alone && none && !p.track(first)->muted && !p.track(second)->solo, "one track alone in solo, and every track again");
    }
    // The best of every take
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        constexpr int LONG = 4 * TICKS_PER_BAR;
        int track, clip;
        // Four passes over the bars 5 to 8, each one a constant: what is heard says which one it is
        const QString path = QDir::temp().filePath(QStringLiteral("halfstar-takes.wav"));
        {
            auto g = p.lock();
            p.clips.clear();
            p.bpm = 120;
            const int rate = 48000, pass = int(double(LONG) / PPQ * 0.5 * rate);
            std::vector<float> sound(size_t(pass) * 4);
            for (size_t i = 0; i < sound.size(); ++i) sound[i] = 0.1f * float(i / size_t(pass) + 1);
            SampleCache::writeWav(path, sound.data(), sound.data(), int(sound.size()), rate, 32, nullptr);
            track = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Voice")).id;
            clip = takes::place(p, track, { path, LONG, 4.0 * LONG, LONG, 2 * LONG, 3 });
        }
        a.selectClip(clip);
        a.notifyChanged(true);
        a.commit(QStringLiteral("test"));
        QQuickWindow window;
        TakesItem view(window.contentItem());
        view.setSize(QSizeF(TakesItem::LEFT_W + 8 + 800, 160));
        const auto heard = [&] {
            QString s;
            auto g = p.lock();
            for (const takes::Part& part : takes::passage(p, a.selectedClip()).parts) s += QStringLiteral("%1:%2-%3 ").arg(part.take + 1).arg(part.from - LONG).arg(part.to - LONG);
            return s.trimmed();
        };
        const auto at = [&](int take, int tick) { return QPointF(view.xOf(LONG + tick), view.row(take - 1).center().y()); };
        const QString whole = heard();
        drag(view, at(2, 400), at(2, 800));
        const QString one = heard();
        drag(view, at(1, 700), at(1, 1000));
        const QString two = heard();
        check(whole == QStringLiteral("4:0-1536") && one == QStringLiteral("4:0-400 2:400-800 4:800-1536") && two == QStringLiteral("4:0-400 2:400-700 1:700-1000 4:1000-1536"), "drag across the takes: the best of each one is heard");
        std::vector<float> L, R;
        std::vector<int> all;
        { auto g = p.lock(); for (const Clip& c : p.clips) all.push_back(c.id); }
        a.engine().renderClips(all, LONG, 2 * LONG, L, R);
        const auto level = [&](int tick) { return L[size_t(double(tick) / LONG * double(L.size()))]; };
        const float k = level(200) / 0.4f;
        bool right = k > 0.3f && std::abs(level(550) / k - 0.2f) < 0.005f && std::abs(level(850) / k - 0.1f) < 0.005f && std::abs(level(1200) / k - 0.4f) < 0.005f, holes = false, jumps = false;
        for (size_t i = 1; i < L.size(); ++i) { holes |= L[i] / k < 0.08f && i > 2000 && i + 2000 < L.size(); jumps |= std::abs(L[i] - L[i - 1]) / k > 0.01f; }
        check(right && !holes && !jumps, "and they melt into one another");
        drag(view, at(2, 700), at(2, 900));
        check(heard() == QStringLiteral("4:0-400 2:400-900 1:900-1000 4:1000-1536"), "the joint between two of them is moved");
        click(view, at(3, 500));
        check(heard() == QStringLiteral("4:0-400 3:400-900 1:900-1000 4:1000-1536"), "a click changes a part");
        click(view, at(4, 500));
        click(view, at(4, 950));
        int count;
        { auto g = p.lock(); count = int(p.clips.size()); }
        check(heard() == QStringLiteral("4:0-1536") && count == 1 && p.clip(a.selectedClip())->fadeIn == 0 && p.clip(a.selectedClip())->fadeOut == 0, "the same take on both sides is one clip again");
        for (int i = 0; i < 5; ++i) a.undo();
        { auto g = p.lock(); clip = p.clips.front().id; }
        a.selectClip(clip);
        check(heard() == QStringLiteral("4:0-400 2:400-800 4:800-1536"), "each change is undone on its own");
        { auto g = p.lock(); clip = p.clips.back().id; }
        a.selectClip(clip);
        a.undo();
        const QString back = heard();
        a.redo();
        check(back == QStringLiteral("4:0-1536") && heard() == QStringLiteral("4:0-400 2:400-800 4:800-1536"), "the takes stay on the screen through undo and redo");
        view.takeApart(0);
        {
            auto g = p.lock();
            const Clip& c = p.clips.back();
            const int i = p.trackIndex(track);
            check(c.track != track && p.tracks[size_t(i) + 1].id == c.track && c.take == 0 && c.offset == 0 && c.start == LONG && c.length == LONG, "a take on a track of its own, to double the voice");
        }
        // Begun late, and in a song whose tempo is not the one it was sung at
        {
            auto g = p.lock();
            p.clips.clear();
            clip = takes::place(p, track, { path, LONG + 200, 3.2 * LONG, LONG, 2 * LONG, 3 });
            const auto whole = [](const Clip&) { return 4 * LONG; };
            takes::use(p, clip, LONG + 600, LONG + 700, 0, whole);
            const auto parts = takes::passage(p, clip).parts;
            takes::use(p, parts[1].clip, LONG + 100, LONG + 300, 0, whole);
            bool sane = true;
            for (const Clip& c : p.clips) sane &= c.length > 0 && c.start >= LONG - 6 && c.start + c.length <= 2 * LONG + 6;
            check(parts.size() == 3 && parts[1].take == 0 && sane && takes::passage(p, parts[1].clip).parts.size() == 5, "a first pass that began late");
        }
        a.notifyChanged(true);
        QFile::remove(path);
    }
    // Several tracks at once
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        std::vector<int> t;
        {
            auto g = p.lock();
            while (p.tracks.size() < 6) p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("More"));
            while (p.tracks.size() > 6) p.removeTrack(p.tracks.back().id);
            for (Track& x : p.tracks) { t.push_back(x.id); x.volume = 0.4f; x.pan = 0; x.muted = x.solo = false; }
            p.track(t[1])->volume = 0.8f;
        }
        a.notifyChanged(true);
        a.commit(QStringLiteral("test"));
        QQuickWindow window;
        ArrangementView view(window.contentItem());
        view.setSize(QSizeF(1200, 700));
        const auto header = [&](int i) { for (const auto& r : view.rows()) if (r.track == t[size_t(i)]) return QPointF(100, r.y + 8); return QPointF(); };
        const auto picked = [&](std::vector<int> wanted) { std::set<int> ids; for (const int i : wanted) ids.insert(t[size_t(i)]); return a.selectedTracks() == ids; };
        click(view, header(0));
        const bool one = picked({ 0 });
        drag(view, header(2), header(2), Qt::ControlModifier);
        const bool two = picked({ 0, 2 });
        drag(view, header(2), header(2), Qt::ControlModifier);
        const bool again = picked({ 0 });
        drag(view, header(2), header(2), Qt::ShiftModifier);
        const bool range = picked({ 0, 1, 2 });
        drag(view, header(1), header(1), Qt::ShiftModifier);
        check(one && two && again && range && picked({ 0, 1 }), "Ctrl+click and Shift+click pick several tracks");
        const auto vol = [&](int i) { auto g = p.lock(); return p.track(t[size_t(i)])->volume; };
        auto& hand = Gestures::instance();
        const QString lead = QStringLiteral("tr/%1/vol").arg(t[0]);
        hand.set(lead, 0.7f, true);         // the second one is at the top
        hand.set(lead, 0.3f, true);
        hand.release(lead);
        check(std::abs(vol(0) - 0.3f) < 1e-4f && std::abs(vol(1) - 0.6f) < 1e-4f && vol(2) == 0.4f, "their faders keep the same distance, even after the top");
        hand.set(lead, 0.6f, false, true);
        check(std::abs(vol(1) - 0.6f) < 1e-4f, "a controller with a fader for each one moves only its own");
        hand.set(QStringLiteral("tr/%1/pan").arg(t[1]), -0.5f, true);
        hand.release(QStringLiteral("tr/%1/pan").arg(t[1]));
        toggleMute(t[1]);
        toggleSolo(t[0], false);
        { auto g = p.lock(); check(p.track(t[0])->pan == -0.5f && p.track(t[2])->pan == 0 && p.track(t[0])->muted && p.track(t[1])->muted && !p.track(t[2])->muted && p.track(t[0])->solo && p.track(t[1])->solo, "pan, mute and solo too"); }
        clearMutes();
        const auto order = [&] { QString s; auto g = p.lock(); for (const Track& x : p.tracks) s += QString::number(std::find(t.begin(), t.end(), x.id) - t.begin()); return s; };
        a.selectTracks({ t[1], t[3] }, t[3]);
        moveTrack(t[3], t[0]);
        const QString moved = order();
        moveTrack(t[1], t[3]);          // among themselves: nothing to do but follow each other
        const QString still = order();
        moveTrack(t[1], 0);
        check(moved == QStringLiteral("130245") && still == QStringLiteral("130245") && order() == QStringLiteral("024513"), "they are moved together, in the same order");
        a.undo();
        click(view, header(3));
        check(picked({ 3 }), "a click on one of them picks it alone");
        // A group and what is in it: the sound does not go down twice
        a.selectTracks({ t[1], t[3] }, t[1]);
        groupTrack(t[1]);
        const int group = a.selectedTrack();
        { auto g = p.lock(); check(p.track(group)->group && groups::members(p, group).size() == 2, "a group is made of them"); }
        a.selectTracks({ group, t[1], t[0] }, group);
        const float inside = vol(1), outside = vol(0);
        float before;
        { auto g = p.lock(); before = p.track(group)->volume; }
        hand.set(QStringLiteral("tr/%1/vol").arg(group), before / 2, true);
        hand.release(QStringLiteral("tr/%1/vol").arg(group));
        check(vol(1) == inside && std::abs(vol(0) - outside / 2) < 1e-4f, "the tracks of a group that moves stay where they are in it");
        a.commit(QStringLiteral("test"));
        const size_t count = p.tracks.size();
        a.selectTracks({ t[0], t[2] }, t[0]);
        duplicateTracks({ t[0], t[2] });
        const bool copies = p.tracks.size() == count + 2 && a.selectedTracks().size() == 2 && !a.selectedTracks().count(t[0]);
        const auto made = a.selectedTracks();
        deleteTracks({ made.begin(), made.end() });
        const bool gone = p.tracks.size() == count && a.selectedTracks().size() == 1;
        a.undo();
        const bool back = p.tracks.size() == count + 2;
        a.undo();
        check(copies && gone && back && p.tracks.size() == count, "copied and deleted together, one step of the history each");
        // Another tab, another track: the others are left
        a.selectTracks({ t[0], t[2] }, t[0]);
        a.selectTrack(t[2]);
        const bool stay = a.selectedTracks().size() == 2;
        a.selectTrack(t[4]);
        const bool left = picked({ 4 });
        a.selectTracks({ t[0], t[2] }, t[0]);
        a.selectTrack(MASTER_ID);
        check(stay && left && a.selectedTracks() == std::set<int> { MASTER_ID }, "another track, or the master, is alone");
    }
    // What is played while the song is recorded
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        AudioEngine& e = a.engine();
        constexpr int BAR = TICKS_PER_BAR;
        int keys, voice;
        {
            auto g = p.lock();
            p.clips.clear();
            p.markers.clear();
            p.bpm = 120;
            p.looping = true;
            p.loopStart = BAR;
            p.loopEnd = 2 * BAR;
            keys = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Keys to record")).id;
            voice = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Voice to record")).id;
        }
        a.notifyChanged(true);
        a.commit(QStringLiteral("test"));
        const auto usual = e.click();
        const auto usualTiming = NoteRecorder::timing();
        auto noCount = usual;
        noCount.countIn = 0;
        e.setClick(noCount);
        e.shutdown();                       // no sound card here: the test asks for the sound itself
        NoteRecorder recorder;
        std::vector<float> out(64 * 2);
        // The song goes on up to a tick, once around the loop when it is behind
        const auto to = [&](double tick) {
            const auto go = [&] { e.audioCallback(out.data(), 64); recorder.follow(); };
            for (int k = 0; k < 4000 && e.positionTicks() > tick; ++k) go();
            for (int k = 0; k < 4000 && e.positionTicks() < tick; ++k) go();
        };
        const auto heard = [&] {
            QStringList l;
            auto g = p.lock();
            for (const Clip& c : p.clips) if (c.track == keys) for (const Note& n : p.pattern(c.patternId)->notes) l << QStringLiteral("%1:%2").arg(c.start + n.start - c.offset - BAR).arg(n.key);
            l.sort();
            return l.join(QLatin1Char(' '));
        };
        const auto about = [](int is, int wanted) { return std::abs(is - wanted) <= 2; };
        a.selectTrack(keys);
        e.setRecordArmed(true, keys);
        check(e.canRecord() && e.recordsNotes() && e.recordedTracks() == 0, "an instrument is recorded without a microphone");
        NoteRecorder::setTiming({ 24, false });
        e.setPosition(BAR);
        e.play();
        to(BAR + 100);
        e.liveNote(keys, 60, 0.7f, true, true);
        e.liveNote(keys, 90, 0.7f, true);           // heard from an editor: nobody plays it
        to(BAR + 180);
        e.liveNote(keys, 60, 0, false);
        e.liveNote(keys, 90, 0, false);
        to(BAR + 380);                              // a little before the first beat of the next pass
        e.liveNote(keys, 64, 0.7f, true, true);
        to(BAR + 60);
        e.liveNote(keys, 64, 0, false);
        to(BAR + 200);
        const QString one = heard();
        int held = 0;
        { auto g = p.lock(); for (const Pattern& x : p.patterns) for (const Note& n : x.notes) if (n.key == 64) held = n.length; }
        e.liveNote(keys, 67, 0.7f, true, true);
        to(BAR + 230);
        e.stop();                                   // the key is still down
        recorder.follow();
        e.liveNote(keys, 67, 0, false);
        int count;
        { auto g = p.lock(); count = int(std::count_if(p.clips.begin(), p.clips.end(), [&](const Clip& c) { return c.track == keys; })); }
        check(one == QStringLiteral("0:64 96:60") && heard() == QStringLiteral("0:64 192:67 96:60") && count == 1, "what is played while the loop goes round is written on the beat, in one clip");
        check(about(held, 64), "a note that is held while the loop starts again keeps its length");
        a.undo();
        const bool back = heard() == QStringLiteral("0:64 96:60") || heard() == QStringLiteral("96:60");
        while (!heard().isEmpty() && a.canUndo()) a.undo();
        check(back && heard().isEmpty(), "Undo takes the last pass back, then the one before");
        // As it was played, triplets, and halfway
        NoteRecorder::setTiming({ 0, false });
        e.setPosition(BAR);
        e.play();
        to(BAR + 107);
        e.liveNote(keys, 60, 0.7f, true, true);
        to(BAR + 113);
        e.liveNote(keys, 60, 0, false);
        to(BAR + 300);
        e.stop();
        recorder.follow();
        int start = -1;
        { auto g = p.lock(); for (const Clip& c : p.clips) if (c.track == keys) start = c.start + p.pattern(c.patternId)->notes.front().start - BAR; }
        check(about(start, 107) && NoteRecorder::Timing { 16, false }.start(35) == 32 && NoteRecorder::Timing { 24, true }.start(100) == 98 && NoteRecorder::Timing { 24, false }.start(100) == 96, "or as it was played, in triplets, or halfway to the grid");
        a.undo();
        // Without a loop: the clip goes on as long as somebody plays, up to the one that is there
        int other;
        {
            auto g = p.lock();
            p.looping = false;
            other = p.addNoteClip(keys, 5 * BAR, BAR).id;
        }
        a.notifyChanged(true);
        a.commit(QStringLiteral("test"));
        NoteRecorder::setTiming({ 24, false });
        e.setPosition(BAR);
        e.play();
        for (int bar = 1; bar < 6; ++bar) {
            to(bar * BAR + 48);
            e.liveNote(keys, 60 + bar, 0.7f, true, true);
            to(bar * BAR + 72);
            e.liveNote(keys, 60 + bar, 0, false);
        }
        e.stop();
        recorder.follow();
        {
            auto g = p.lock();
            std::vector<Clip> mine;
            for (const Clip& c : p.clips) if (c.track == keys) mine.push_back(c);
            std::sort(mine.begin(), mine.end(), [](const Clip& x, const Clip& y) { return x.start < y.start; });
            check(mine.size() == 2 && mine[0].start == BAR && mine[0].length == 4 * BAR && p.pattern(mine[0].patternId)->notes.size() == 4 && mine[1].id == other && p.pattern(mine[1].patternId)->notes.size() == 1,
                  "the clip gets longer while somebody plays, and stops at the next one");
        }
        // Only the loop section again
        const bool punchWas = QSettings().value("recording/punch", false).toBool();
        QSettings().setValue("recording/punch", true);
        { auto g = p.lock(); p.loopStart = 2 * BAR; p.loopEnd = 3 * BAR; }
        e.setPosition(2 * BAR);
        e.play();
        to(BAR + 100);
        e.liveNote(keys, 50, 0.7f, true, true);     // before the section: to get into it
        to(BAR + 120);
        e.liveNote(keys, 50, 0, false);
        to(2 * BAR + 96);
        e.liveNote(keys, 80, 0.7f, true, true);
        to(2 * BAR + 120);
        e.liveNote(keys, 80, 0, false);
        to(3 * BAR + 40);
        e.stop();
        recorder.follow();
        QSettings().setValue("recording/punch", punchWas);
        {
            QStringList l;
            auto g = p.lock();
            for (const Clip& c : p.clips) if (c.track == keys) for (const Note& n : p.pattern(c.patternId)->notes) if (n.start >= c.offset && n.start < c.offset + c.length) l << QString::number(n.key);
            l.sort();
            check(l.join(QLatin1Char(' ')) == QStringLiteral("61 63 64 65 80"), "or only the loop section again: what is around it stays");
        }
        e.setRecordArmed(true, voice);
        check(!e.recordsNotes() && e.isRecordedOn(voice), "an audio track is recorded from its input, as before");
        e.setRecordArmed(false, 0);
        e.setClick(usual);
        NoteRecorder::setTiming(usualTiming);
    }
    // Playing by hand
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        auto& hand = Playing::instance();
        const bool wasIn = hand.inScale();
        const int wasTouch = hand.touch();
        int synth, pads;
        {
            auto g = p.lock();
            p.scale = ScaleType::Major;
            p.scaleRoot = 0;
            synth = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Hand")).id;
            pads = p.addTrack(TrackKind::Instrument, InstrumentType::DrumPads, QStringLiteral("Hits")).id;
        }
        a.notifyChanged(true);
        a.selectTrack(synth);
        hand.setInScale(true);
        const bool moved = hand.key(60) == 60 && hand.key(61) == 60 && hand.key(66) == 65 && hand.key(127) == 127 && hand.key(1) == 0;
        a.selectTrack(pads);
        const bool drums = hand.key(61) == 61;
        a.selectTrack(synth);
        { auto g = p.lock(); p.scale = ScaleType::None; }
        emit a.projectChanged();
        const bool none = hand.key(61) == 61;
        hand.setInScale(false);
        check(moved && drums && none, "only notes of the scale, except for drums");
        hand.setTouch(Playing::Light);
        const float light = hand.velocity(0.3f);
        hand.setTouch(Playing::Heavy);
        const float heavy = hand.velocity(0.3f);
        hand.setTouch(Playing::Always);
        check(light > 0.4f && heavy < 0.2f && hand.velocity(0.1f) == hand.velocity(0.9f), "light, heavy, or always the same");
        hand.setTouch(wasTouch);
        hand.setInScale(wasIn);
        // Letters: from an octave to the next, and a key that is down ends the note that it began
        Studio studio;
        a.engine().takePlayed(true);
        studio.shiftKeys(1);
        const bool up = studio.keyOctave() == 1;
        for (int i = 0; i < 5; ++i) studio.shiftKeys(1);
        const bool stops = studio.keyOctave() == 3;
        studio.shiftKeys(-3);
        const int before = int(a.engine().capturedNotes(synth).size());
        studio.pianoKey(Qt::Key_Z, 0x2C, true, false);
        studio.shiftKeys(1);
        studio.pianoKey(Qt::Key_Z, 0x2C, false, false);
        studio.pianoKey(Qt::Key_Z, 0x2C, true, false);
        studio.pianoKey(Qt::Key_Z, 0x2C, false, false);
        studio.shiftKeys(-1);
        const auto notes = a.engine().capturedNotes(synth);
        check(up && stops && int(notes.size()) == before + 2 && notes.back().key == notes[notes.size() - 2].key + 12, "the letters play an octave higher or lower");
    }
    // Without a mouse, and without a screen
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        int first, second, one, two, below;
        {
            auto g = p.lock();
            p.clips.clear();
            p.patterns.clear();
            p.loopStart = TICKS_PER_BAR;
            p.loopEnd = 2 * TICKS_PER_BAR;
            first = p.tracks[0].id;
            second = p.tracks[1].id;
            one = p.addNoteClip(first, TICKS_PER_BAR, TICKS_PER_BAR).id;
            two = p.addNoteClip(first, 3 * TICKS_PER_BAR, TICKS_PER_BAR).id;
            below = p.addNoteClip(second, 3 * TICKS_PER_BAR, TICKS_PER_BAR).id;
        }
        a.notifyChanged(true);
        a.selectTrack(first);
        a.commit(QStringLiteral("test"));
        QString said;
        const auto heard = QObject::connect(&a, &App::statusMessage, [&](const QString& text) { said = text; });
        QQuickWindow window;
        const auto press = [](QQuickItem& view, std::initializer_list<int> keys, Qt::KeyboardModifiers mods = Qt::NoModifier) { for (const int k : keys) { QKeyEvent e(QEvent::KeyPress, k, mods); QCoreApplication::sendEvent(&view, &e); } };
        const auto hits = [&](int track) { Note n; const Clip* c = p.noteClipAt(track, TICKS_PER_BAR); const Pattern* pat = c ? p.pattern(c->patternId) : nullptr; std::vector<int> out; if (pat) for (const Note& x : pat->notes) out.push_back(x.start / TICKS_PER_STEP); return out; };
        {
            SequencerView view(window.contentItem());
            view.setSize(QSizeF(700, 200));
            press(view, { Qt::Key_Right, Qt::Key_Right, Qt::Key_Right, Qt::Key_Return });
            check(hits(first) == std::vector<int> { 2 } && said == p.track(first)->name + QStringLiteral(", 2.1.3: on"), "keyboard: a hit is put in the Sequencer, and said");
            press(view, { Qt::Key_Down, Qt::Key_End, Qt::Key_Enter });
            check(a.selectedTrack() == second && hits(second) == std::vector<int> { 15 } && view.stepX(15) + view.stepW() - view.scrollX <= 700, "on another row, that comes into view");
            press(view, { Qt::Key_Enter, Qt::Key_Delete });
            check(hits(second).empty() && said.endsWith(QStringLiteral("off")), "and taken away");
            a.undo();
            check(hits(second).size() == 1, "undo brings it back");
        }
        {
            ArrangementView view(window.contentItem());
            view.setSize(QSizeF(900, 400));
            a.selectClip(0);
            press(view, { Qt::Key_Down });
            const bool began = a.selectedClip() == one;
            press(view, { Qt::Key_Right }, Qt::ControlModifier);
            const bool next = a.selectedClip() == two;
            press(view, { Qt::Key_Right }, Qt::ControlModifier);
            const bool end = a.selectedClip() == two;
            press(view, { Qt::Key_Down });
            check(began && next && end && a.selectedClip() == below && said.contains(QStringLiteral("bar 4, 1 bar, 0 notes")), "keyboard: from clip to clip in the Arrangement");
            press(view, { Qt::Key_Up });
            press(view, { Qt::Key_Left }, Qt::ControlModifier);
            check(a.selectedClip() == one, "and back");
        }
        {
            { auto g = p.lock(); auto& notes = p.pattern(p.clip(one)->patternId)->notes; notes.clear(); for (const int key : { 67, 60, 64 }) { Note n; n.key = key; n.start = (key - 60) * TICKS_PER_STEP; notes.push_back(n); } }
            PianoRollView view(window.contentItem());
            view.setSize(QSizeF(700, 300));
            a.openPianoRoll(one);
            press(view, { Qt::Key_Right, Qt::Key_Right }, Qt::ControlModifier);
            const bool told = said.startsWith(noteName(64)) && said.contains(QStringLiteral("2 of 3"));
            press(view, { Qt::Key_Up });
            check(told && p.pattern(p.clip(one)->patternId)->notes[2].key == 65, "keyboard: from note to note in the Piano roll, then it is moved");
        }
        QObject::disconnect(heard);
        // What a screen reader is told, in the real interface
        QQmlEngine engine;
        qmlRegisterType<KnobItem>("AccessTest", 1, 0, "Knob");
        qmlRegisterType<FaderItem>("AccessTest", 1, 0, "Fader");
        QQmlComponent made(&engine);
        made.setData(QStringLiteral("import QtQuick\nimport AccessTest\nItem { Knob { objectName: \"knob\"; paramId: \"tr/%1/pan\" } Fader { objectName: \"fader\"; trackId: %1; height: 200 } }").arg(first).toUtf8(), QUrl());
        const std::unique_ptr<QObject> root(made.create());
        auto* knob = root ? root->findChild<KnobItem*>(QStringLiteral("knob")) : nullptr;
        auto* fader = root ? root->findChild<FaderItem*>(QStringLiteral("fader")) : nullptr;
        if (!knob || !fader) { check(false, qPrintable(made.errorString())); }
        else {
            qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
            const int steps = int(a.history().size());
            press(*knob, { Qt::Key_Up, Qt::Key_Up, Qt::Key_PageUp });
            check(std::abs(p.track(first)->pan - 0.24f) < 0.01f && int(a.history().size()) == steps + 1, "keyboard: a knob is turned, in one step of the history");
            press(*knob, { Qt::Key_Delete });
            check(p.track(first)->pan == 0.f, "and goes back to normal");
            fader->setValue(-6);
            press(*fader, { Qt::Key_Down });
            check(std::abs(fader->value() + 6.5) < 0.05 && fader->readout() == QStringLiteral("-6.5"), "a fader moves by half a decibel");
            for (int i = 0; i < 40; ++i) press(*fader, { Qt::Key_PageDown });
            const bool silent = p.track(first)->volume < 1e-3f;
            press(*fader, { Qt::Key_Up });
            check(silent && fader->value() > -70, "down to silence, and up again");
            fader->setValue(-6);
            for (QQuickItem* item : { static_cast<QQuickItem*>(knob), static_cast<QQuickItem*>(fader) }) { QFocusEvent e(QEvent::FocusIn, Qt::TabFocusReason); QCoreApplication::sendEvent(item, &e); }
            const auto* k = QAccessible::queryAccessibleInterface(knob);
            auto* f = QAccessible::queryAccessibleInterface(fader);
            const QString track = p.track(first)->name;
            if (k && f) fprintf(stderr, "     \"%s\" \"%s\", \"%s\" \"%s\"\n", qPrintable(k->text(QAccessible::Name)), qPrintable(k->text(QAccessible::Description)), qPrintable(f->text(QAccessible::Name)), qPrintable(f->text(QAccessible::Description)));
            check(k && k->role() == QAccessible::Dial && k->text(QAccessible::Name) == QStringLiteral("Pan, ") + track, "a screen reader is told what a knob is");
            check(f && f->role() == QAccessible::Slider && f->text(QAccessible::Description) == QStringLiteral("-6.0 dB"), "and how loud a track is");
            auto* values = f ? f->valueInterface() : nullptr;
            check(values && std::abs(values->currentValue().toDouble() + 6) < 0.05, "as a number too");
            if (values) values->setCurrentValue(-12.0);
            check(std::abs(fader->value() + 12) < 0.05, "it can change it");
        }
    }
    // A big song: each editor is drawn while it scrolls, in the time of one image
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        const QString sound = p.tracks.front().samplePath;
        int first = 0;
        {
            auto g = p.lock();
            p.clips.clear();
            p.patterns.clear();
            p.loopStart = 0;
            p.loopEnd = 16 * TICKS_PER_BAR;
            for (int t = 0; t < 100; ++t) {
                const bool audio = t % 4 == 3;
                const int track = p.addTrack(audio ? TrackKind::Audio : TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Track %1").arg(t)).id;
                for (int c = 0; c < 32; ++c) {
                    if (audio) {
                        Clip x;
                        x.id = p.newId();
                        x.type = ClipType::Audio;
                        x.track = track;
                        x.start = c * 4 * TICKS_PER_BAR;
                        x.length = 4 * TICKS_PER_BAR;
                        x.audioPath = sound;
                        p.clips.push_back(x);
                    } else {
                        const Clip& x = p.addNoteClip(track, c * 4 * TICKS_PER_BAR, 4 * TICKS_PER_BAR);
                        if (!first) first = x.id;
                        for (int n = 0; n < 64; ++n) { Note note; note.key = 48 + (n * 7 + t) % 36; note.start = n * TICKS_PER_STEP; note.length = TICKS_PER_STEP; p.pattern(x.patternId)->notes.push_back(note); }
                    }
                }
            }
            ++p.structureVersion;
        }
        a.notifyChanged(true);
        a.selectClip(first);
        QQuickWindow window;
        const auto time = [&](CanvasItem& view, const char* what) {
            view.setSize(QSizeF(1600, 900));
            view.setZoomX(0.1);
            QImage image(1600, 900, QImage::Format_ARGB32_Premultiplied);
            std::vector<double> took;
            for (int i = 0; i < 40; ++i) {
                view.scrollBy(23, 7);
                QElapsedTimer clock;
                clock.start();
                QPainter painter(&image);
                view.paint(&painter);
                painter.end();
                took.push_back(double(clock.nsecsElapsed()) * 1e-6);
            }
            std::sort(took.begin(), took.end());
            fprintf(stderr, "     %s: %.1f ms for one image, %.1f at the most\n", what, took[took.size() / 2], took.back());
            return took[took.size() / 2];
        };
        double slowest = 0;
        { ArrangementView view(window.contentItem()); slowest = std::max(slowest, time(view, "Arrangement, 100 tracks, 3200 clips")); }
        { PianoRollView view(window.contentItem()); slowest = std::max(slowest, time(view, "Piano roll")); }
        { SequencerView view(window.contentItem()); slowest = std::max(slowest, time(view, "Sequencer, 100 tracks")); }
        check(slowest < 60, "the editors stay quick with a big song");
    }
    // The command palette
    {
        QQmlEngine engine;
        QQmlComponent made(&engine, QUrl(QStringLiteral("qrc:/qml/PaletteSearch.qml")));
        const std::unique_ptr<QObject> search(made.create());
        check(search != nullptr, "the search of the palette is there");
        const auto score = [&](const char* title, const char* words, const char* typed) {
            QVariant result;
            if (search) QMetaObject::invokeMethod(search.get(), "score", Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, QString::fromUtf8(title)), Q_ARG(QVariant, QString::fromUtf8(words)), Q_ARG(QVariant, QString::fromUtf8(typed)));
            return result.toDouble();
        };
        check(score("Try another mix (keeps this one)", "Mixer", "tempo") < 0 && score("Save as a template…", "Project", "tempo") < 0 && score("New project from template: Pop", "", "tempo") < 0, "letters here and there are no answer");
        check(score("Export (WAV / FLAC / MP3 / stems)…", "render bounce Project", "bounce") > 0 && score("Export (WAV / FLAC / MP3 / stems)…", "", "mp3 exp") > 0, "a command is found by another name, and by words in any order");
        check(score("Mixer", "", "mix") > score("Try another mix", "", "mix") && score("Check the mix…", "", "mix") > score("Remix", "", "mix"), "the beginning of a title comes first");
        check(score("Piano roll", "", "pr") > 0 && score("Piano roll", "", "rp") < 0 && score("Réverbe", "", "reverbe") > 0, "initials, and accents or not");
    }
    fprintf(stderr, failures ? "SELFTEST FAILED\n" : "SELFTEST OK\n");
    a.engine().shutdown();
    return failures;
}

} // namespace halfstar

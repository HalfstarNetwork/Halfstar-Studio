#include "StepGraph.h"
#include "core/App.h"
#include "core/NoteEdits.h"
#include "core/Pads.h"
#include "core/Section.h"
#include "core/StepTools.h"
#include "core/Turns.h"
#include "ui/TrackActions.h"

#include <QMenu>
#include <QSettings>
#include <cmath>

namespace halfstar {

static constexpr int kPitchRange = 24;    // semitones up and down
static const int kRolls[] = { 1, 2, 3, 4, 6, 8 };

StepGraph::StepGraph(QQuickItem* parent) : CrispItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setAntialiasing(true);
    m_mode = std::clamp(QSettings().value("sequencer/graph", 0).toInt(), 0, 7);
    auto& a = App::get();
    connect(&a, &App::projectChanged, this, [this] { update(); emit trackChanged(); });
    connect(&a, &App::notesChanged, this, [this] { update(); emit trackChanged(); });
    connect(&a, &App::padSelected, this, [this] { update(); emit trackChanged(); });
    connect(&a, &App::trackSelected, this, [this] { update(); emit trackChanged(); });
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

void StepGraph::setView(SequencerView* v) {
    if (v == m_view) return;
    m_view = v;
    if (v) {
        connect(v, &CanvasItem::scrollChanged, this, [this] { update(); });
        connect(v, &SequencerView::stepsEdited, this, [this] { update(); });
    }
    emit viewChanged();
}

void StepGraph::setMode(int m) {
    if (m == m_mode) return;
    m_mode = m;
    QSettings().setValue("sequencer/graph", m);
    emit modeChanged();
    update();
}

QString StepGraph::track() const {
    auto& a = App::get();
    auto g = a.project().lock();
    const Track* t = a.project().track(a.selectedTrack());
    if (t && pads::is(*t)) return pads::name(*t, a.selectedPad());
    return t && t->isInstrument() ? t->name : QString();
}

double StepGraph::valueOf(const Note& n, int root) const {
    if (m_mode == 1) return std::clamp((n.key - root) / double(2 * kPitchRange) + 0.5, 0.0, 1.0);
    if (m_mode == 2) {
        int i = 0;
        while (i < 5 && kRolls[i] < n.roll) ++i;
        return (i + 1) / 6.0;
    }
    if (m_mode == 3) return n.chance;
    if (m_mode == 4) return 0.5 - steps::offsetOf(n) / (2.0 * steps::MOST_OFF);      // late is down: behind the beat
    if (m_mode == 5) return 1.0 - turns::indexOf(n) / double(turns::all().size() - 1);
    if (m_mode == 6) return 0.5 + n.pan / 2.0;
    if (m_mode == 7) return 0.5 + n.fine / (2.0 * Note::MAX_FINE);
    return n.velocity;
}

void StepGraph::paint(QPainter* pp) {
    QPainter& p = *pp;
    const auto& t = Theme::c();
    const double left = SequencerView::HEADER_W;
    crisp::fill(p, QRectF(left, 0, width() - left, height()), t.field);
    if (!m_view) return;
    auto& a = App::get();
    auto g = a.project().lock();
    const Track* tr = a.project().track(a.selectedTrack());
    if (!tr || !tr->isInstrument()) return;
    p.setClipRect(QRectF(left, 0, width() - left, height()));
    const double top = 8, h = height() - 14;
    const bool centred = m_mode == 1 || m_mode == 4 || m_mode >= 6;
    const double ticksPerMs = a.project().tempoAt(a.project().loopStart) / 60000.0 * PPQ;
    if (centred) crisp::hline(p, top + h / 2, left, width(), t.gridMajor);
    else for (int i = 1; i < 4; ++i) crisp::hline(p, top + h * i / 4, left, width(), t.gridMinor);
    const int root = defaultKey(tr->id);
    p.setFont(Theme::uiFont(7.5));
    for (int s = 0; s < m_view->steps(); ++s) {
        const double x = m_view->stepX(s) - m_view->scrollX, w = m_view->stepW() - 3;
        if (x + w < left || x > width()) continue;
        if (s % SequencerView::beatSteps() == 0) crisp::vline(p, x - 4, 0, height(), t.gridMinor);
        Note n;
        if (!m_view->readStep(tr->id, s, &n)) {
            crisp::fill(p, QRectF(x, top + h - 2, w, 2), t.stepOff);
            continue;
        }
        const double v = valueOf(n, root), y = top + (1 - v) * h;
        const QRectF bar = centred ? QRectF(x, std::min(y, top + h / 2), w, std::max(2.0, std::abs(y - top - h / 2))) : QRectF(x, y, w, top + h - y);
        QColor body = tr->color;
        body.setAlpha(110);
        crisp::fill(p, bar, body);
        crisp::fill(p, QRectF(x, y - 1.5, w, 3), tr->color);
        const int ms = m_mode == 4 ? int(std::lround(steps::offsetOf(n) / ticksPerMs)) : 0;
        const auto whole = [](float v) { const int i = int(std::lround(v)); return i ? QStringLiteral("%1%2").arg(i > 0 ? QStringLiteral("+") : QString()).arg(i) : QString(); };
        const QString label = m_mode == 6 ? (n.pan == 0 ? QString() : QString::number(int(std::lround(std::abs(n.pan) * 100))) + (n.pan < 0 ? QStringLiteral(" L") : QStringLiteral(" R"))) : m_mode == 7 ? whole(n.fine) : m_mode == 5 ? turns::shortName(n.every, n.turn) : m_mode == 4 ? (ms ? QStringLiteral("%1%2").arg(ms > 0 ? QStringLiteral("+") : QString()).arg(ms) : QString()) : m_mode == 1 ? noteName(n.key) : m_mode == 2 ? (n.roll > 1 ? QStringLiteral("×%1").arg(n.roll) : QString())
                            : m_mode == 3 && n.chance < 1.f && w > 14 ? QString::number(int(std::lround(n.chance * 100))) : QString();
        if (!label.isEmpty()) {
            p.setPen(t.text);
            p.drawText(QRectF(x - 6, y < 18 ? y + 3 : y - 15, w + 12, 12), Qt::AlignCenter, label);
        }
    }
}

void StepGraph::edit(const QPointF& pt, bool reset) {
    if (!m_view || pt.x() < SequencerView::HEADER_W) return;
    auto& a = App::get();
    const int track = a.selectedTrack(), step = m_view->stepAt(pt.x() + m_view->scrollX);
    if (step < 0) return;
    const double v = std::clamp(1.0 - (pt.y() - 8) / (height() - 14), 0.0, 1.0);
    const int root = defaultKey(track);
    QString text;
    double bpm;
    { auto g = a.project().lock(); bpm = a.project().tempoAt(a.project().loopStart); }
    if (m_mode == 1 && m_view->currentKey() >= 0) { emit a.statusMessage(QStringLiteral("On drum pads, a note is a sound: tune the pad itself, in its instrument tab.")); return; }
    const bool done = m_view->editStep(track, step, [&](Note& n) {
        if (m_mode == 1) {
            const int key = reset ? root : root + int(std::round((v - 0.5) * 2 * kPitchRange));
            n.key = std::clamp(key, 0, 127);
            text = noteName(n.key);
        } else if (m_mode == 2) {
            n.roll = reset ? 1 : kRolls[std::clamp(int(v * 6), 0, 5)];
            text = QStringLiteral("Roll ×%1").arg(n.roll);
        } else if (m_mode == 3) {
            n.chance = reset || v > 0.97 ? 1.f : std::max(0.05f, float(std::round(v * 20) / 20));
            text = n.chance >= 1.f ? QStringLiteral("Always plays") : QStringLiteral("Plays %1 % of the time").arg(int(std::lround(n.chance * 100)));
        } else if (m_mode == 4) {
            int off = reset ? 0 : int(std::lround((0.5 - v) * 2 * steps::MOST_OFF));
            if (std::abs(off) < 2) off = 0;         // on the grid is easy to find again
            steps::setOffset(n, off);
            const int ms = int(std::lround(std::abs(steps::offsetOf(n)) * 60000.0 / PPQ / bpm));
            text = !ms ? QStringLiteral("On the grid") : steps::offsetOf(n) > 0 ? QStringLiteral("%1 ms late").arg(ms) : QStringLiteral("%1 ms early").arg(ms);
        } else if (m_mode == 5) {
            const auto& list = turns::all();
            const auto& t = list[reset ? 0 : size_t(std::lround((1 - v) * double(list.size() - 1)))];
            turns::set(n, t);
            text = turns::name(t.every, t.turn);
        } else if (m_mode >= 6) {
            const float at = reset || std::abs(v - 0.5) < 0.03 ? 0.f : float(v * 2 - 1);
            if (m_mode == 6) { n.pan = std::round(at * 50) / 50; text = noteedits::panText(n.pan); }
            else { n.fine = std::round(at * Note::MAX_FINE); text = noteedits::fineText(n.fine); }
        } else {
            n.velocity = reset ? 0.8f : std::max(0.05f, float(v));
            text = QStringLiteral("Velocity %1 %").arg(int(n.velocity * 100));
        }
    });
    if (!done) return;
    m_changed = true;
    emit a.statusMessage(text);
    update();
    m_view->update();
}

void StepGraph::mousePressEvent(QMouseEvent* e) { m_changed = false; e->accept(); m_last = e->position(); edit(e->position(), e->button() == Qt::RightButton); }
void StepGraph::mouseMoveEvent(QMouseEvent* e) {
    alongMouse(m_last, e->position(), [&](const QPointF& at) { edit(at, e->buttons() & Qt::RightButton); });
    m_last = e->position();
}
void StepGraph::mouseReleaseEvent(QMouseEvent*) {
    if (!m_changed) return;
    m_changed = false;
    emit App::get().notesChanged(0);
    App::get().commit(m_mode == 1 ? QStringLiteral("Step pitch") : m_mode == 2 ? QStringLiteral("Step rolls") : m_mode == 3 ? QStringLiteral("Chance") : m_mode == 4 ? QStringLiteral("Step timing") : m_mode == 5 ? QStringLiteral("Turns") : m_mode == 6 ? QStringLiteral("Step pan") : m_mode == 7 ? QStringLiteral("Step tuning") : QStringLiteral("Velocity"));
}

// Edits of the whole row
int StepGraph::length() const {
    auto& a = App::get();
    auto g = a.project().lock();
    const Track* t = a.project().track(a.selectedTrack());
    if (!t || !t->isInstrument()) return 0;
    section::SectionClip s;
    return section::active(a.project(), t->id, a.selectedClip(), &s) ? s.period / TICKS_PER_STEP : section::length(a.project()) / TICKS_PER_STEP;
}

void StepGraph::setLength(int count) {
    auto& a = App::get();
    const int clip = a.clipForSection(a.selectedTrack(), true);
    int meet;
    {
        auto g = a.project().lock();
        const Clip* c = a.project().clip(clip);
        Pattern* p = c ? a.project().pattern(c->patternId) : nullptr;
        if (!p) return;
        steps::setLength(*p, count);
        meet = section::barsToMeet(a.project());
        if (meet * barTicks() <= section::length(a.project())) meet = 0;
    }
    emit a.notesChanged(0);
    a.commit(QStringLiteral("Length of the row"));
    if (meet) emit a.statusMessage(QStringLiteral("The rows meet again after %1 bars, the section is shorter: Length can extend it").arg(meet));
}

void StepGraph::extendSection(int bars) {
    auto& a = App::get();
    { auto g = a.project().lock(); section::extend(a.project(), bars); }
    a.notifyChanged(false);
    a.commit(QStringLiteral("Extend the section"));
}

void StepGraph::showLengthMenu() {
    const int now = length();
    if (!now) return;
    auto& a = App::get();
    int sectionSteps, meet;
    {
        auto g = a.project().lock();
        sectionSteps = section::length(a.project()) / TICKS_PER_STEP;
        meet = section::barsToMeet(a.project());
    }
    QMenu m;
    const auto add = [&](const QString& text, int count) {
        QAction* act = m.addAction(text, [this, count] { setLength(count); });
        act->setCheckable(true);
        act->setChecked(count == now);
    };
    for (const int count : { 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 }) if (count != SequencerView::barSteps()) add(QStringLiteral("%1 steps").arg(count), count);
    m.addSeparator();
    const int bar = SequencerView::barSteps();
    for (int count = bar; count < sectionSteps; count *= 2) add(count == bar ? QStringLiteral("1 bar") : QStringLiteral("%1 bars").arg(count / bar), count);
    add(QStringLiteral("The whole section"), sectionSteps);
    if (meet * bar > sectionSteps) {
        m.addSeparator();
        m.addAction(QStringLiteral("Extend the section to %1 bars, where the rows meet").arg(meet), [this, meet] { extendSection(meet); });
    }
    m.exec(QCursor::pos());
}

void StepGraph::showToolsMenu() {
    auto& a = App::get();
    const int track = a.selectedTrack();
    if (this->track().isEmpty()) return;
    static std::vector<Note> clipboard;
    static int clipboardLength = 0;
    // On drum pads, a row is the notes of one pad: the others are put aside during the edit
    const int pad = m_view ? m_view->currentKey() : -1;
    auto apply = [track, pad](const QString& label, const std::function<void(Pattern&)>& fn) {
        auto& a = App::get();
        const int clip = a.clipForSection(track, true);
        {
            auto g = a.project().lock();
            const Clip* c = a.project().clip(clip);
            Pattern* p = c ? a.project().pattern(c->patternId) : nullptr;
            if (!p) return;
            std::vector<Note> others;
            if (pad >= 0) for (const Note& n : p->notes) if (n.key != pad) others.push_back(n);
            if (pad >= 0) std::erase_if(p->notes, [pad](const Note& n) { return n.key != pad; });
            fn(*p);
            p->notes.insert(p->notes.end(), others.begin(), others.end());
        }
        emit a.notesChanged(0);
        a.commit(label);
    };
    QMenu m;
    const int key = defaultKey(track);
    for (const auto& [name, every] : { std::pair("Fill every 2 steps", 2), std::pair("Fill every 4 steps", 4), std::pair("Fill every 8 steps", 8), std::pair("Fill every step", 1) })
        m.addAction(QString::fromLatin1(name), [=] { apply(QStringLiteral("Fill steps"), [=](Pattern& p) { steps::fill(p, every, key); }); });
    QMenu* even = m.addMenu(QStringLiteral("Spread evenly"));
    for (const auto& [hits, over] : { std::pair(3, 8), { 5, 8 }, { 3, 16 }, { 5, 16 }, { 7, 16 }, { 9, 16 }, { 11, 16 }, { 13, 16 } })
        even->addAction(QStringLiteral("%1 hits in %2 steps").arg(hits).arg(over), [=] { apply(QStringLiteral("Spread evenly"), [=](Pattern& p) { steps::spread(p, hits, over, key); }); });
    QMenu* ending = m.addMenu(QStringLiteral("Fill at the end"));
    static unsigned fills = 1;
    for (const auto& [name, how] : { std::pair("Last beat: sixteenth notes", steps::Ending::Sixteenths), { "Last beat: roll", steps::Ending::Roll },
                                     { "Last bar: faster and faster", steps::Ending::BuildUp }, { "Last bar: by chance, another one each time", steps::Ending::Chance } })
        ending->addAction(QString::fromLatin1(name), [=] { const int bar = barTicks(); apply(QStringLiteral("Fill at the end"), [=](Pattern& p) { steps::ending(p, how, key, bar, ++fills); }); });
    m.addSeparator();
    m.addAction(QStringLiteral("Shift left"), [=] { apply(QStringLiteral("Shift steps"), [](Pattern& p) { steps::shift(p, -1); }); });
    m.addAction(QStringLiteral("Shift right"), [=] { apply(QStringLiteral("Shift steps"), [](Pattern& p) { steps::shift(p, 1); }); });
    m.addAction(QStringLiteral("Reverse"), [=] { apply(QStringLiteral("Reverse steps"), [](Pattern& p) { steps::reverse(p); }); });
    m.addSeparator();
    static unsigned seed = 1;
    QMenu* loud = m.addMenu(QStringLiteral("Velocity"));
    loud->addAction(QStringLiteral("Accent the beats"), [=] { apply(QStringLiteral("Accent"), [](Pattern& p) { steps::accent(p, 4); }); });
    loud->addAction(QStringLiteral("Vary the off-beats"), [=] { apply(QStringLiteral("Vary"), [](Pattern& p) { steps::vary(p, 4, 0.6f); }); });
    loud->addAction(QStringLiteral("Crescendo"), [=] { apply(QStringLiteral("Crescendo"), [](Pattern& p) { steps::ramp(p, true); }); });
    loud->addAction(QStringLiteral("Decrescendo"), [=] { apply(QStringLiteral("Decrescendo"), [](Pattern& p) { steps::ramp(p, false); }); });
    loud->addAction(QStringLiteral("Humanize"), [=] { apply(QStringLiteral("Humanize"), [](Pattern& p) { steps::humanize(p, 0.12f, ++seed); }); });
    QMenu* time = m.addMenu(QStringLiteral("Timing"));
    time->addAction(QStringLiteral("Laid back: a little later"), [=] { apply(QStringLiteral("Step timing"), [](Pattern& p) { steps::nudge(p, 2); }); });
    time->addAction(QStringLiteral("Pushed: a little earlier"), [=] { apply(QStringLiteral("Step timing"), [](Pattern& p) { steps::nudge(p, -2); }); });
    time->addAction(QStringLiteral("Humanize"), [=] { apply(QStringLiteral("Humanize"), [](Pattern& p) { steps::loosen(p, 3, ++seed); }); });
    time->addAction(QStringLiteral("Back on the grid"), [=] { apply(QStringLiteral("Step timing"), [](Pattern& p) { for (Note& n : p.notes) steps::setOffset(n, 0); }); });
    m.addAction(QStringLiteral("Always play every step"), [=] { apply(QStringLiteral("Chance"), [](Pattern& p) { for (Note& n : p.notes) { n.chance = 1.f; turns::set(n, { 1, 1 }); } }); });
    m.addSeparator();
    m.addAction(QStringLiteral("Copy the row"), [=] {
        auto& a = App::get();
        const int clip = a.clipForSection(track, false);
        auto g = a.project().lock();
        const Clip* c = a.project().clip(clip);
        if (const Pattern* p = c ? a.project().pattern(c->patternId) : nullptr) {
            clipboard.clear();
            for (const Note& n : p->notes) if (pad < 0 || n.key == pad) clipboard.push_back(n);
            clipboardLength = p->length;
        }
    });
    m.addAction(QStringLiteral("Paste the row"), [=] {
        apply(QStringLiteral("Paste row"), [pad](Pattern& p) {
            p.notes.clear();
            for (Note n : clipboard) for (int at = n.start; at < p.length; at += std::max(TICKS_PER_STEP, clipboardLength)) { n.start = at; if (pad >= 0) n.key = pad; p.notes.push_back(n); }
        });
    })->setEnabled(clipboardLength > 0);
    m.addAction(QStringLiteral("Clear the row"), [=] { apply(QStringLiteral("Clear row"), [](Pattern& p) { p.notes.clear(); }); });
    m.exec(QCursor::pos());
}

} // namespace halfstar

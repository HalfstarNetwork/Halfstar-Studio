#include "SequencerView.h"
#include "core/App.h"
#include "core/Gestures.h"
#include "core/Arranging.h"
#include "core/Pads.h"
#include "core/Turns.h"
#include "ui/Icons.h"
#include "ui/TrackActions.h"
#include "ui/widgets/Meter.h"

#include <QHash>
#include <QImage>
#include <QFileInfo>
#include <QMenu>
#include <QPainter>
#include <QTimer>
#include <QSettings>
#include <QWheelEvent>
#include <map>
#include <set>

namespace halfstar {

static const int kRolls[] = { 1, 2, 3, 4, 6, 8 };

// Pattern position (ticks) of a project tick inside a clip
static int localTick(const Clip& c, const Pattern& p, int tick) {
    const int plen = std::max(TICKS_PER_STEP, p.length);
    return ((tick - c.start + c.offset) % plen + plen) % plen;
}

// The step a note is on: the nearest one. Notes that were humanized or played are rarely exactly
// on the grid
static bool onStep(const Note& n, int local, const Pattern& p) {
    const int plen = std::max(TICKS_PER_STEP, p.length);
    return n.start < plen && (n.start + TICKS_PER_STEP / 2) / TICKS_PER_STEP * TICKS_PER_STEP % plen == local;
}

SequencerView::SequencerView(QQuickItem* parent) : CanvasItem(parent) {
    auto& a = App::get();
    connect(&a, &App::projectChanged, this, &SequencerView::reload);
    connect(&a, &App::notesChanged, this, [this] { update(); });
    connect(&a, &App::trackSelected, this, [this] { update(); emit sectionChanged(); });
    connect(&a, &App::padSelected, this, [this] { update(); emit stepsEdited(); });
    connect(&a, &App::marksChanged, this, [this] { update(); });
    connect(&UiClock::instance(), &UiClock::tick, this, [this] {
        const int step = playStep();   // repaints once per step, not on every frame
        if (step != m_playStep) { m_playStep = step; update(); }
    });
    rowHeight = std::clamp(QSettings().value("sequencer/rowHeight", 34.0).toDouble(), 26.0, 80.0);
    reload();
}

std::vector<TrackReorder::Slot> SequencerView::trackPlaces() const {
    std::vector<TrackReorder::Slot> out;
    for (size_t i = 0; i < m_rows.size(); ++i) {
        const double bottom = double(RULER_H + (i + 1) * rowH());
        if (m_rows[i].first) out.push_back({ m_rows[i].track, double(RULER_H + i * rowH()), bottom });
        else out.back().bottom = bottom;     // pads move together
    }
    return out;
}

void SequencerView::zoomed(Qt::Orientation) { QSettings().setValue("sequencer/rowHeight", rowHeight); }

int SequencerView::playStep() const {
    auto& a = App::get();
    if (!a.engine().isPlaying()) return -1;
    auto g = a.project().lock();
    const int pos = int(a.engine().positionTicks()) - a.project().loopStart;
    return pos >= 0 && pos < steps() * TICKS_PER_STEP ? pos / TICKS_PER_STEP : -1;
}

void SequencerView::reload() {
    std::vector<Line> rows;
    {
        auto& p = App::get().project();
        auto g = p.lock();
        for (auto& t : p.tracks) {
            if (!t.isInstrument()) continue;
            if (!pads::is(t)) { rows.push_back({ t.id, -1, true }); continue; }
            // The pads that have a sound, the kick at the bottom of the kit first
            bool first = true;
            for (int i = 0; i < pads::COUNT; ++i) if (!pads::path(t, i).isEmpty()) { rows.push_back({ t.id, pads::keyOf(i), first }); first = false; }
            if (first) rows.push_back({ t.id, pads::keyOf(0), true });
        }
    }
    m_rows = std::move(rows);
    contentChanged();
    emit sectionChanged();
}

bool SequencerView::current(const Line& l) const {
    auto& a = App::get();
    if (l.track != a.selectedTrack()) return l.key < 0 && a.selectedTracks().count(l.track);     // picked with it
    return (l.key < 0 || l.key == pads::keyOf(a.selectedPad()));
}

void SequencerView::pick(const Line& l) {
    if (l.key >= 0) App::get().selectPad(pads::padOf(l.key));
    App::get().selectTrack(l.track);
}

int SequencerView::currentKey() const {
    auto& a = App::get();
    auto g = a.project().lock();
    const Track* t = a.project().track(a.selectedTrack());
    return t && pads::is(*t) ? pads::keyOf(a.selectedPad()) : -1;
}

// The same, as a setting: "tr/3/pan"
static QString knobParam(int track, int key, int which) {
    if (key < 0) return QStringLiteral("tr/%1/%2").arg(track).arg(which == 0 ? QStringLiteral("pan") : QStringLiteral("vol"));
    return QStringLiteral("tr/%1/p/%2").arg(track).arg(pads::param(pads::padOf(key), which == 0 ? PadP::Pan : PadP::Level));
}

float* SequencerView::knobValue(int track, int key, int which) const {
    Track* t = App::get().project().track(track);
    if (!t) return nullptr;
    if (key < 0) return which == 0 ? &t->pan : &t->volume;
    const size_t i = size_t(pads::param(pads::padOf(key), which == 0 ? PadP::Pan : PadP::Level));
    return i < t->params.size() ? &t->params[i] : nullptr;
}

int SequencerView::beatSteps() { return meter().pulseTicks() / TICKS_PER_STEP; }
int SequencerView::barSteps() { return barTicks() / TICKS_PER_STEP; }

int SequencerView::stepW() const {
    const int n = steps();
    const double room = width() - HEADER_W - 24 - (n / beatSteps()) * GROUP_GAP - (n / barSteps()) * BAR_GAP;
    return std::clamp(int(room / n), MIN_STEP_W, MAX_STEP_W);
}

int SequencerView::steps() const {
    auto& p = App::get().project();
    return std::clamp((p.loopEnd - p.loopStart) / TICKS_PER_STEP, barSteps(), 256);
}

QSize SequencerView::contentSize() const {
    auto g = App::get().project().lock();
    return { int(stepX(steps())) + 12, RULER_H + int(m_rows.size() + 1) * rowH() + 8 };   // + the "Add track" row
}

double SequencerView::swing() const {
    auto& a = App::get();
    auto g = a.project().lock();
    if (const Clip* c = a.project().noteClipAt(a.selectedTrack(), a.project().loopStart))
        if (const Pattern* pat = a.project().pattern(c->patternId)) return pat->swing;
    return 0;
}

void SequencerView::setSwing(double v, bool commit) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        if (Clip* c = a.project().noteClipAt(a.selectedTrack(), a.project().loopStart))
            if (Pattern* p = a.project().pattern(c->patternId)) p->swing = float(v);
    }
    if (commit) a.commit(QStringLiteral("Swing"));
    emit sectionChanged();
}

int SequencerView::dropTarget(qreal y) const {
    if (y < RULER_H) return -1;
    const int r = rowAt(y);
    return r >= 0 ? r : -2;
}

void SequencerView::dragHover(qreal, qreal vy, bool active) {
    const int t = active ? dropTarget(vy + scrollY) : -1;
    if (t != m_dropRow) { m_dropRow = t; update(); }
}

void SequencerView::dropItems(const QStringList& items, qreal, qreal vy) {
    const int target = dropTarget(vy + scrollY);
    m_dropRow = -1;
    update();
    if (target == -1) return;
    int trackId = target >= 0 ? m_rows[size_t(target)].track : 0;
    // On the row of a pad: its sound; the next ones go on the free pads
    int pad = target >= 0 ? pads::padOf(m_rows[size_t(target)].key) : -1;
    for (const QString& it : items) {
        if (pad >= 0 && isSoundItem(it)) { setPadSound(trackId, pad, it); pad = -1; continue; }
        // several sounds on one row: the first replaces, the others make new tracks
        const int id = dropOnTrack(trackId, it);
        bool onPads = false;
        { auto g = App::get().project().lock(); const Track* t = App::get().project().track(id); onPads = t && pads::is(*t); }
        if (id && !onPads) trackId = 0;
    }
}

bool SequencerView::hasGrooves() const { return !Extensions::get().grooves.isEmpty(); }

void SequencerView::showGrooveMenu() {
    QMenu menu;
    QSettings settings;
    arranging::GrooveOptions options { settings.value("grooves/tempo", false).toBool(), settings.value("grooves/sounds", false).toBool() };
    QMap<QString, QMenu*> styles;
    for (const auto& g : Extensions::get().grooves) {
        if (!styles.contains(g.style)) styles[g.style] = menu.addMenu(menuText(g.style));
        styles[g.style]->addAction(QStringLiteral("%1  ·  %2 BPM").arg(g.name).arg(g.bpm), [&g, options] { arranging::applyGroove(g, options); });
    }
    menu.addSeparator();
    auto option = [&](const QString& text, const char* key, bool on) {
        QAction* act = menu.addAction(text, [key, on] { QSettings().setValue(key, !on); });
        act->setCheckable(true);
        act->setChecked(on);
    };
    option(QStringLiteral("Set the tempo of the style"), "grooves/tempo", options.setTempo);
    option(QStringLiteral("Use the sounds of the style"), "grooves/sounds", options.useSounds);
    menu.exec(QCursor::pos());
}

void SequencerView::clearSection() {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Project& pr = a.project();
        // Only the steps on the screen: a pattern can be longer than the section, and a section can have several clips
        for (const Line& l : m_rows) {
            if (!l.first) continue;
            std::map<Pattern*, std::set<int>> shown;
            for (int s = 0; s < steps(); ++s) {
                const int tick = pr.loopStart + s * TICKS_PER_STEP;
                const Clip* c = pr.noteClipAt(l.track, tick);
                if (Pattern* p = c ? pr.pattern(c->patternId) : nullptr) shown[p].insert(localTick(*c, *p, tick));
            }
            for (auto& [p, places] : shown) std::erase_if(p->notes, [&, p = p](const Note& n) { return std::any_of(places.begin(), places.end(), [&](int local) { return onStep(n, local, *p); }); });
        }
    }
    emit a.notesChanged(0);
    a.commit(QStringLiteral("Clear the section"));
}

QRectF SequencerView::knobRect(int row, int which) const {
    const double y = RULER_H + row * rowH();
    return QRectF(scrollX + HEADER_W - 54 + which * 24, y + (rowH() - 20) / 2.0, 20, 20);
}

int SequencerView::knobAt(const QPointF& pos, int* row) const {
    *row = rowAt(pos.y());
    if (*row < 0) return -1;
    for (int k = 0; k < 2; ++k) if (knobRect(*row, k).adjusted(-2, -4, 2, 4).contains(pos)) return k;
    return -1;
}

void SequencerView::addSampleTracks(const QStringList& files) {
    for (const QString& f : files) {
        const QString p = f.startsWith(QStringLiteral("file:")) ? QUrl(f).toLocalFile() : f;
        static const QStringList exts = { "wav", "mp3", "flac", "ogg", "aif", "aiff" };
        if (exts.contains(QFileInfo(p).suffix().toLower()))
            addTrack(TrackKind::Instrument, InstrumentType::Sampler, QFileInfo(p).completeBaseName(), p);
    }
}

int SequencerView::stepAt(double x) const {
    const int n = steps();
    for (int s = 0; s < n; ++s)
        if (x >= stepX(s) - 2 && x < stepX(s) + stepW()) return s;
    return -1;
}

bool SequencerView::readStep(int track, int step, Note* out) const {
    auto& pr = App::get().project();
    auto g = pr.lock();
    const int tick = pr.loopStart + step * TICKS_PER_STEP;
    const Clip* c = pr.noteClipAt(track, tick);
    const Pattern* p = c ? pr.pattern(c->patternId) : nullptr;
    if (!p) return false;
    const int local = localTick(*c, *p, tick);
    const int key = currentKey();
    for (const Note& n : p->notes) if (onStep(n, local, *p) && (key < 0 || n.key == key)) { *out = n; return true; }
    return false;
}

bool SequencerView::editStep(int track, int step, const std::function<void(Note&)>& fn) {
    auto& pr = App::get().project();
    auto g = pr.lock();
    const int tick = pr.loopStart + step * TICKS_PER_STEP;
    const Clip* c = pr.noteClipAt(track, tick);
    Pattern* p = c ? pr.pattern(c->patternId) : nullptr;
    if (!p) return false;
    const int local = localTick(*c, *p, tick);
    bool any = false;
    const int key = currentKey();
    for (Note& n : p->notes) if (onStep(n, local, *p) && (key < 0 || n.key == key)) { fn(n); any = true; }
    return any;
}

int SequencerView::rowAt(double y) const {
    if (y < RULER_H) return -1;
    const int r = int((y - RULER_H) / rowH());
    return r < int(m_rows.size()) ? r : -1;
}

bool SequencerView::setStep(int row, int step, bool on) {
    if (row < 0 || row >= int(m_rows.size()) || step < 0) return false;
    auto& a = App::get();
    const Line line = m_rows[size_t(row)];
    const int trackId = line.track;
    int start;
    { auto g = a.project().lock(); start = a.project().loopStart; }
    const int clipId = a.clipAtTick(trackId, start + step * TICKS_PER_STEP, on); // a new clip where the section is empty
    if (!clipId) return false;
    auto g = a.project().lock();
    Clip* c = a.project().clip(clipId);
    Pattern* p = c ? a.project().pattern(c->patternId) : nullptr;
    if (!p) return false;
    const int tick = a.project().loopStart + step * TICKS_PER_STEP;
    if (tick < c->start || tick >= c->start + c->length) return false;
    const int local = localTick(*c, *p, tick);
    auto& notes = p->notes;
    auto it = std::find_if(notes.begin(), notes.end(), [&](const Note& n) { return onStep(n, local, *p) && plays(line, n); });
    if (on && it == notes.end()) {
        Note n;
        n.start = local;
        n.length = TICKS_PER_STEP;
        n.key = line.key < 0 ? defaultKey(trackId) : line.key;
        notes.push_back(n);
        return true;
    }
    if (!on && it != notes.end()) {
        notes.erase(std::remove_if(notes.begin(), notes.end(), [&](const Note& n) { return onStep(n, local, *p) && plays(line, n); }), notes.end());
        return true;
    }
    return false;
}

void SequencerView::paintCanvas(QPainter& pa, const QRect& vis) {
    const auto& t = Theme::c();
    auto& a = App::get();
    crisp::fill(pa, vis, t.panel);
    pa.setRenderHint(QPainter::Antialiasing);
    {
        auto g = a.project().lock();
        Project& pr = a.project();
        const int n = steps();

        const int playStep = this->playStep();
        // Steps are many and alike: each colour is drawn once, then stamped
        const qreal ratio = pa.combinedTransform().m11();
        const QSizeF size(stepW() - 3, rowH() - 8);
        QHash<QRgb, QImage> stamps;
        const auto stamp = [&](const QPointF& at, const QColor& c) {
            QImage& image = stamps[c.rgba()];
            if (image.isNull()) {
                image = QImage((size * ratio).toSize().expandedTo({ 1, 1 }), QImage::Format_ARGB32_Premultiplied);
                image.setDevicePixelRatio(ratio);
                image.fill(Qt::transparent);
                QPainter p(&image);
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(Qt::NoPen);
                p.setBrush(c);
                p.drawRoundedRect(QRectF(QPointF(), size), 2.5, 2.5);
            }
            pa.drawImage(crisp::snapped(pa, QRectF(at, size)).topLeft(), image);
        };
        for (size_t row = 0; row < m_rows.size(); ++row) {
            pr.letSoundPass();
            const Line& line = m_rows[row];
            const Track* tr = pr.track(line.track);
            if (!tr) continue;
            const qreal y = RULER_H + row * rowH();
            if (y + rowH() < vis.top() || y > vis.bottom()) continue;
            if (current(line)) crisp::fill(pa, QRectF(HEADER_W, y, cw(), rowH()), t.panelAlt);
            const QColor col = tr->color.isValid() ? tr->color : t.accent;
            // The clips of the row, looked for once: a song has thousands of them, and a row dozens of steps
            std::vector<const Clip*> inRow;
            const int end = pr.loopStart + n * TICKS_PER_STEP;
            for (const Clip& c : pr.clips) if (c.type == ClipType::Notes && c.track == tr->id && c.start < end && c.start + c.length > pr.loopStart) inRow.push_back(&c);
            const auto clipAt = [&](int tick) {     // as Project::noteClipAt()
                const Clip* best = nullptr;
                for (const Clip* c : inRow) if (tick >= c->start && tick < c->start + c->length && (!best || c->start > best->start)) best = c;
                return best;
            };
            const Clip* c = nullptr;
            const Pattern* p = nullptr;
            for (int s = 0; s < n; ++s) {
                const int tick = pr.loopStart + s * TICKS_PER_STEP;
                const QRectF r(stepX(s), y + 4, stepW() - 3, rowH() - 8);
                if (r.right() < vis.left() || r.left() > vis.right()) continue;
                if (const Clip* now = clipAt(tick); now != c) {
                    c = now;
                    p = c ? pr.pattern(c->patternId) : nullptr;
                }
                const Note* on = nullptr;
                if (p) {
                    const int local = localTick(*c, *p, tick);
                    for (auto& note : p->notes) if (onStep(note, local, *p) && plays(line, note)) { on = &note; break; }
                }
                pa.setPen(Qt::NoPen);
                QColor cc = col;
                if (on) cc.setAlphaF(on->mute ? 0.2 : 0.5 + 0.5 * on->velocity);
                else {
                    cc = (s / beatSteps()) % 2 == 0 ? t.stepOffAlt : t.stepOff;
                    if (!c) cc.setAlphaF(0.55); // no clip there yet
                }
                // A row with a length of its own: its repeats are paler, and each one begins with a mark
                const int period = p ? std::max(TICKS_PER_STEP, p->length) : 0;
                const bool own = p && period % pr.meter.barTicks() != 0, repeat = own && tick - std::max(c->start, pr.loopStart) >= period;
                if (repeat) pa.setOpacity(0.55);
                stamp(r.topLeft(), cc);
                if (repeat) pa.setOpacity(1);
                if (repeat && localTick(*c, *p, tick) == 0) crisp::fill(pa, QRectF(r.left() - 2.5, r.top(), 2, r.height()), t.accent);
                if (s == playStep) {
                    pa.setBrush(t.dark ? QColor(255, 255, 255, on ? 80 : 30) : QColor(0, 0, 0, on ? 40 : 20));
                    pa.drawRoundedRect(r, 2.5, 2.5);
                }
                if (on && on->chance < 1.f) {      // a gauge on top: how often it plays
                    pa.setBrush(QColor(0, 0, 0, 90));
                    pa.drawRect(QRectF(r.left() + 2, r.top() + 2, r.width() - 4, 3));
                    pa.setBrush(QColor(255, 255, 255, 210));
                    pa.drawRect(QRectF(r.left() + 2, r.top() + 2, std::max(1.5, (r.width() - 4) * on->chance), 3));
                }
                if (on && on->every != 1 && r.width() > 13 && r.height() > 15) {       // it waits for its turn
                    pa.setFont(Theme::uiFont(r.width() > 24 ? 7.5 : 6.5, QFont::DemiBold));
                    pa.setPen(Theme::inkOn(col));
                    const QString turn = turns::shortName(on->every, on->turn);
                    if (pa.fontMetrics().horizontalAdvance(turn) <= r.width()) pa.drawText(r, Qt::AlignCenter, turn);
                    pa.setPen(Qt::NoPen);
                }
                if (on && on->roll > 1) {
                    pa.setBrush(QColor(0, 0, 0, 110));
                    const qreal w = (r.width() - 4) / on->roll;
                    for (int k = 0; k < on->roll; ++k)
                        pa.drawRect(QRectF(r.left() + 2 + k * w + 0.5, r.bottom() - 4, std::max(1.0, w - 1.5), 2));
                }
            }
            pa.setPen(QPen(t.border, 1));
            crisp::line(pa, QPointF(HEADER_W, y + rowH() - 0.5), QPointF(cw(), y + rowH() - 0.5));
        }

        // Ruler: bars and beats of the loop section
        crisp::fill(pa, QRectF(vis.left(), scrollY, vis.width(), RULER_H), t.panel);
        pa.setPen(QPen(t.border, 1));
        crisp::line(pa, QPointF(vis.left(), scrollY + RULER_H - 0.5), QPointF(vis.right(), scrollY + RULER_H - 0.5));
        QFont f = Theme::uiFont(8);
        pa.setFont(f);
        for (int s = 0; s < n; s += beatSteps()) {
            const int bar = (pr.loopStart + s * TICKS_PER_STEP) / pr.meter.barTicks() + 1;
            const int beat = s % barSteps() / beatSteps() + 1;
            pa.setPen(beat == 1 ? t.text : t.textDim);
            pa.drawText(QRectF(stepX(s), scrollY + 2, stepW() * beatSteps(), RULER_H - 4), Qt::AlignLeft | Qt::AlignVCenter,
                        beat == 1 ? QString::number(bar) : QStringLiteral("%1.%2").arg(bar).arg(beat));
        }

    }
    if (m_cursorShown && hasActiveFocus())
        for (size_t i = 0; i < m_rows.size(); ++i) if (current(m_rows[i])) {
            pa.setBrush(Qt::NoBrush);
            pa.setPen(QPen(t.text, 2));
            pa.drawRoundedRect(QRectF(stepX(m_cursor) - 1, RULER_H + double(i) * rowH() + 3, stepW() - 1, rowH() - 6), 5, 5);
        }
    paintHeaders(pa);
}

// Track headers, pinned to the left edge of the view
void SequencerView::paintHeaders(QPainter& p) {
    const auto& t = Theme::c();
    auto& a = App::get();
    const qreal hx = scrollX;
    crisp::fill(p, QRectF(hx, scrollY, HEADER_W, height()), t.panel);
    auto g = a.project().lock();
    p.save();
    p.setClipRect(QRectF(hx, scrollY + RULER_H, HEADER_W, height() - RULER_H));
    for (size_t row = 0; row < m_rows.size(); ++row) {
        a.project().letSoundPass();
        const Line& line = m_rows[row];
        const Track* tr = a.project().track(line.track);
        if (!tr) continue;
        const QRectF r(hx, RULER_H + row * rowH(), HEADER_W, rowH());
        if (r.bottom() < scrollY || r.top() > scrollY + height()) continue;
        const bool sel = current(line);
        const QString name = line.key < 0 ? tr->name : pads::name(*tr, pads::padOf(line.key));
        crisp::fill(p, r, sel ? t.panelAlt : t.panel);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(tr->color);
        // one strip for all the pads of a track
        const bool last = row + 1 >= m_rows.size() || m_rows[row + 1].first;
        p.drawRoundedRect(QRectF(r.left() + 6, r.top() + (line.first ? 6 : -1), 4, r.height() - (line.first ? 6 : -1) - (last ? 6 : 0)), 2, 2);
        // Those of a pad are its own. All are lit when the whole kit is silenced, or in solo
        const int pad = line.key < 0 ? -1 : pads::padOf(line.key);
        const bool muted = tr->muted || pads::muted(*tr, pad), alone = tr->solo || pads::solo(*tr, pad);
        // mute
        const QRectF mute(r.left() + 16, r.center().y() - 11, 22, 22);
        if (muted) { p.setBrush(QColor(0xff, 0xb3, 0x40)); p.drawRoundedRect(mute, 5, 5); }
        Icons::get(Icons::Id::Mute).paint(&p, mute.adjusted(4, 4, -4, -4).toRect(), Qt::AlignCenter,
                                          muted ? QIcon::Active : QIcon::Normal);
        // solo
        const QRectF solo(r.left() + 40, r.center().y() - 9, 18, 18);
        if (alone) { p.setPen(Qt::NoPen); p.setBrush(QColor(0x3b, 0x8d, 0xe0)); p.drawRoundedRect(solo, 5, 5); }
        p.setFont(Theme::uiFont(8, QFont::DemiBold));
        p.setPen(alone ? QColor(255, 255, 255) : t.textDim);
        p.drawText(solo, Qt::AlignCenter, QStringLiteral("S"));
        QFont f = Theme::uiFont(9.5, sel ? QFont::DemiBold : QFont::Normal);
        p.setFont(f);
        p.setPen(tr->muted || (pad >= 0 && pads::silent(*tr, pad)) ? t.textDim : t.text);
        QRectF text(r.left() + 64, r.top(), HEADER_W - 64 - 60, r.height());
        if (line.first) text.setRight(text.right() - paintTrackMarks(p, tr->id, text.right(), r.center().y()));
        p.drawText(text, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(f).elidedText(name, Qt::ElideRight, int(text.width())));
        // pan and volume
        for (int k = 0; k < 2; ++k) {
            const QRectF kr = knobRect(int(row), k).adjusted(2.5, 2.5, -2.5, -2.5);
            const float* value = knobValue(line.track, line.key, k);
            if (!value) continue;
            const float v = k == 0 ? (*value + 1.f) * 0.5f : *value;
            const int start = 225 * 16, sweep = int(-270 * 16 * v);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(t.dark ? QColor(255, 255, 255, 40) : QColor(0, 0, 0, 40), 2.5, Qt::SolidLine, Qt::FlatCap));
            p.drawArc(kr, start, -270 * 16);
            p.setPen(QPen(tr->color, 2.5, Qt::SolidLine, Qt::FlatCap));
            if (k == 0) p.drawArc(kr, 90 * 16, int(-135 * 16 * *value)); // from the centre
            else p.drawArc(kr, start, sweep);
            const double angle = (225 - 270 * v) * M_PI / 180.0;
            p.setPen(QPen(t.text, 1.5));
            p.drawLine(kr.center(), kr.center() + QPointF(std::cos(angle), -std::sin(angle)) * (kr.width() / 2 - 2.5));
        }
        p.setPen(QPen(t.border, 1));
        crisp::line(p, QPointF(r.left(), r.bottom() - 0.5), QPointF(r.right(), r.bottom() - 0.5));
    }
    // "Add track" row under the last track
    {
        const QRectF r(hx, RULER_H + m_rows.size() * rowH(), HEADER_W, rowH());
        const bool hot = m_dropRow == -2 || m_hoverAdd;
        if (hot) crisp::fill(p, r, t.hover);
        Icons::get(Icons::Id::Plus).paint(&p, QRect(int(r.left()) + 18, int(r.center().y()) - 7, 14, 14));
        p.setFont(Theme::uiFont(9.5));
        p.setPen(hot ? t.text : t.textDim);
        p.drawText(r.adjusted(42, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft,
                   m_dropRow == -2 ? QStringLiteral("Drop here for a new track") : QStringLiteral("Add track"));
    }
    m_reorder.paint(p, QRectF(hx, scrollY, HEADER_W, height()), trackPlaces());
    p.restore();
    // drop target while dragging from the Browser
    if (m_dropRow >= 0) {
        const QRectF r(hx + 1, RULER_H + m_dropRow * rowH() + 1, cw() - hx - 2, rowH() - 2);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(t.accent, 2));
        p.setBrush(QColor(t.accent.red(), t.accent.green(), t.accent.blue(), 30));
        p.drawRoundedRect(r, 5, 5);
    }
    crisp::fill(p, QRectF(hx, scrollY, HEADER_W, RULER_H), t.panel);
    p.setPen(QPen(t.border, 1));
    crisp::line(p, QPointF(hx, scrollY + RULER_H - 0.5), QPointF(hx + HEADER_W, scrollY + RULER_H - 0.5));
    crisp::line(p, QPointF(hx + HEADER_W - 0.5, scrollY), QPointF(hx + HEADER_W - 0.5, scrollY + height()));
}

void SequencerView::canvasPress(QMouseEvent* e) {
    const QPointF pos = e->position();
    const int row = rowAt(pos.y());
    if (row < 0) {
        const double addTop = RULER_H + m_rows.size() * rowH();
        if (pos.y() >= addTop && pos.y() < addTop + rowH() && pos.x() < scrollX + HEADER_W) {
            QMenu m;
            fillAddTrackMenu(&m);
            m.exec(e->globalPosition().toPoint());
        }
        return;
    }
    auto& a = App::get();
    const Line line = m_rows[size_t(row)];
    const int trackId = line.track;
    const bool more = pos.x() < scrollX + HEADER_W && e->button() == Qt::LeftButton && (e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier));
    if (!more) pick(line);
    if (pos.x() < scrollX + HEADER_W) {
        // header: mute toggle, or the track menu on right click
        if (e->button() == Qt::RightButton) { showTrackMenu(trackId, e->globalPosition().toPoint()); return; }
        int knobRow = -1;
        if (const int k = knobAt(pos, &knobRow); k >= 0 && e->button() == Qt::LeftButton) {
            auto g = a.project().lock();
            if (const float* v = knobValue(trackId, line.key, k)) { m_knob = k; m_knobTrack = trackId; m_knobKey = line.key; m_knobY = pos.y(); m_knobStart = *v; }
            return;
        }
        const bool own = line.key >= 0 && !(e->modifiers() & Qt::ShiftModifier);      // Shift: the whole kit
        if (own && pos.x() >= scrollX + 16 && pos.x() < scrollX + 60) {
            const bool solo = pos.x() >= scrollX + 38;
            bool whole = false;
            { auto g = a.project().lock(); if (const Track* t = a.project().track(trackId)) whole = solo ? t->solo : t->muted; }
            if (whole) { if (solo) toggleSolo(trackId, false); else toggleMute(trackId); }
            else if (solo) togglePadSolo(trackId, pads::padOf(line.key), e->modifiers() & Qt::ControlModifier);
            else togglePadMute(trackId, pads::padOf(line.key));
            return;
        }
        if (pos.x() >= scrollX + 38 && pos.x() < scrollX + 60) {
            toggleSolo(trackId, e->modifiers() & Qt::ControlModifier);
            return;
        }
        if (pos.x() >= scrollX + 16 && pos.x() < scrollX + 38) {
            toggleMute(trackId);
            return;
        }
        if (more) a.pickTrack(trackId, e->modifiers() & Qt::ControlModifier, e->modifiers() & Qt::ShiftModifier);
        else if (e->button() == Qt::LeftButton) m_reorder.press(trackId, pos.y());
        return;
    }
    const int s = stepAt(pos.x());
    if (s < 0) return;
    m_cursor = s;
    m_cursorShown = false;
    if (e->button() == Qt::RightButton) {
        // cycle the roll of the step: x2, x3 (triplet), x4, x6, x8
        bool changed = false;
        {
            auto g = a.project().lock();
            const int tick = a.project().loopStart + s * TICKS_PER_STEP;
            Clip* c = a.project().noteClipAt(trackId, tick);
            Pattern* p = c ? a.project().pattern(c->patternId) : nullptr;
            if (!p) return;
            const int local = localTick(*c, *p, tick);
            for (auto& n : p->notes)
                if (onStep(n, local, *p) && plays(line, n)) {
                    int idx = 0;
                    for (int i = 0; i < 6; ++i) if (kRolls[i] == n.roll) idx = i;
                    n.roll = kRolls[(idx + 1) % 6];
                    changed = true;
                    break;
                }
        }
        if (changed) { update(); emit a.notesChanged(0); a.commit(QStringLiteral("Roll")); }
        return;
    }
    if (e->button() != Qt::LeftButton) return;
    bool isOn = false;
    {
        auto g = a.project().lock();
        const int tick = a.project().loopStart + s * TICKS_PER_STEP;
        Clip* c = a.project().noteClipAt(trackId, tick);
        Pattern* p = c ? a.project().pattern(c->patternId) : nullptr;
        if (p) {
            const int local = localTick(*c, *p, tick);
            isOn = std::any_of(p->notes.begin(), p->notes.end(), [&](const Note& n) { return onStep(n, local, *p) && plays(line, n); });
        }
    }
    m_paintRow = row;
    m_paintState = isOn ? 0 : 1;
    m_changed = setStep(row, s, m_paintState == 1);
    m_paintStep = s;
    emit stepsEdited();
    if (m_paintState == 1 && !a.engine().isPlaying()) {
        const int key = line.key < 0 ? defaultKey(trackId) : line.key;
        a.engine().liveNote(trackId, key, 0.8f, true);
        QTimer::singleShot(160, &a, [trackId, key] { App::get().engine().liveNote(trackId, key, 0.f, false); });
    }
    update();
}

std::optional<cursors::Kind> SequencerView::cursorAt(const QPointF& pos, Qt::KeyboardModifiers) const {
    using cursors::Kind;
    if (m_reorder.active()) return Kind::Grabbing;
    if (m_knob >= 0) return Kind::SizeV;
    if (m_paintState >= 0) return m_paintState ? Kind::Pencil : Kind::Eraser;
    const int row = rowAt(pos.y());
    if (pos.x() < scrollX + HEADER_W) {
        if (m_hoverAdd) return Kind::Pointer;
        if (row < 0) return Kind::Arrow;
        int knobRow = -1;
        if (knobAt(pos, &knobRow) >= 0) return Kind::SizeV;
        const double x = pos.x() - scrollX;
        return m_rows[size_t(row)].first && x >= 16 && x < 60 ? Kind::Pointer : Kind::Grab;
    }
    const int s = row < 0 ? -1 : stepAt(pos.x());
    if (s < 0) return Kind::Arrow;
    // A step that is on is taken away by a click
    auto& p = App::get().project();
    auto g = p.lock();
    const Line& line = m_rows[size_t(row)];
    const int tick = p.loopStart + s * TICKS_PER_STEP;
    const Clip* c = p.noteClipAt(line.track, tick);
    const Pattern* pattern = c ? p.pattern(c->patternId) : nullptr;
    if (!pattern) return Kind::Pencil;
    const int local = localTick(*c, *pattern, tick);
    return std::any_of(pattern->notes.begin(), pattern->notes.end(), [&](const Note& n) { return onStep(n, local, *pattern) && plays(line, n); }) ? Kind::Eraser : Kind::Pencil;
}

Qt::Orientations SequencerView::dragScrolls() const {
    return m_reorder.track() ? Qt::Orientations(Qt::Vertical) : m_paintState >= 0 ? Qt::Orientations(Qt::Horizontal) : Qt::Orientations();
}

QString SequencerView::canvasHint(const QPointF& pos, QRectF* part) const {
    if (m_knob >= 0 || m_reorder.track() || pos.x() >= scrollX + HEADER_W) return {};
    const int row = rowAt(pos.y());
    if (row < 0) return {};
    const double y = RULER_H + row * rowH();
    int knobRow = -1;
    if (const int k = knobAt(pos, &knobRow); k >= 0) {
        *part = knobRect(row, k);
        return k == 0 ? QStringLiteral("Pan\nLeft or right. Drag up or down") : QStringLiteral("Volume\nDrag up or down");
    }
    const double x = pos.x() - scrollX;
    const Line& line = m_rows[size_t(row)];
    if (line.key >= 0 && x >= 60) {
        *part = QRectF(scrollX + 60, y, HEADER_W - 120, rowH());
        return QStringLiteral("Pad\nOne sound of the drum pads. Drop another one here. Double-click: the sixteen pads. Right-click: more actions");
    }
    *part = QRectF(scrollX + (x < 38 ? 16 : 38), y + rowH() / 2.0 - 11, 22, 22);
    if (line.key >= 0 && x >= 16 && x < 38) return QStringLiteral("Mute\nSilences this pad. Shift+click: the whole kit");
    if (line.key >= 0 && x >= 38 && x < 60) return QStringLiteral("Solo\nOnly the pads in solo are heard. Ctrl+click: this one alone. Shift+click: the whole kit, among the tracks");
    if (x >= 16 && x < 38) return QStringLiteral("Mute\nSilences this track");
    if (x >= 38 && x < 60) return QStringLiteral("Solo\nOnly the tracks in solo are heard");
    if (x < 60) return {};
    *part = QRectF(scrollX + 60, y, HEADER_W - 120, rowH());
    return QStringLiteral("Track\nDouble-click: its instrument. Right-click: more actions. Drag to reorder. F2: rename");
}

void SequencerView::canvasMove(QMouseEvent* e) {
    const QPointF pos = e->position();
    if (m_knob >= 0) {
        const float range = m_knob == 0 ? 2.f : 1.f;
        const float d = float((m_knobY - pos.y()) / ((e->modifiers() & Qt::ShiftModifier) ? 600.0 : 120.0)) * range;
        QString text;
        {
            auto g = App::get().project().lock();
            const Track* tr = App::get().project().track(m_knobTrack);
            if (float* value = knobValue(m_knobTrack, m_knobKey, m_knob); value && tr) {
                float v = *value;
                const QString name = m_knobKey < 0 ? tr->name : pads::name(*tr, pads::padOf(m_knobKey));
                v = std::clamp(m_knobStart + d, m_knob == 0 ? -1.f : 0.f, 1.f);
                if (m_knob == 0 && std::abs(v) < 0.04f) v = 0.f;
                Gestures::instance().set(knobParam(m_knobTrack, m_knobKey, m_knob), v, true);
                text = m_knob == 0 ? QStringLiteral("%1 · Pan %2").arg(name, v == 0 ? QStringLiteral("centre") : QStringLiteral("%1 % %2").arg(int(std::abs(v) * 100)).arg(v < 0 ? "left" : "right"))
                                   : QStringLiteral("%1 · Volume %2 %").arg(name).arg(int(v * 100));
            }
        }
        emit App::get().statusMessage(text);
        update();
        return;
    }
    if (m_reorder.track()) {
        m_reorder.move(pos.y(), trackPlaces());
        update();
        return;
    }
    const double addTop = RULER_H + m_rows.size() * rowH();
    const bool overAdd = pos.y() >= addTop && pos.y() < addTop + rowH() && pos.x() < scrollX + HEADER_W;
    if (overAdd != m_hoverAdd) { m_hoverAdd = overAdd; update(); }
    if (overAdd) return;
    if (m_paintState < 0) return;
    // A quick mouse jumps over steps: they are painted too
    const int s = stepAt(pos.x());
    if (s < 0 || s == m_paintStep) return;
    for (int i = m_paintStep; i != s;) {
        i += s > i ? 1 : -1;
        m_changed |= setStep(m_paintRow, i, m_paintState == 1);
    }
    m_paintStep = s;
    emit stepsEdited();
    update();
}

// The grid without a mouse: arrows go from step to step, Enter puts a hit or takes it away. Letters
// and the space bar keep their use
void SequencerView::keyPressEvent(QKeyEvent* e) {
    if (m_rows.empty() || (e->modifiers() & (Qt::AltModifier | Qt::MetaModifier))) { CanvasItem::keyPressEvent(e); return; }
    int row = 0;
    for (size_t i = 0; i < m_rows.size(); ++i) if (current(m_rows[i])) row = int(i);
    const int leap = e->modifiers() & Qt::ControlModifier ? beatSteps() : 1, last = steps() - 1, from = std::clamp(m_cursor, 0, last);
    int to = from, line = row;
    bool enter = false;
    switch (e->key()) {
    case Qt::Key_Left: to = from - leap; break;
    case Qt::Key_Right: to = from + leap; break;
    case Qt::Key_Up: line = row - 1; break;
    case Qt::Key_Down: line = row + 1; break;
    case Qt::Key_Home: to = 0; break;
    case Qt::Key_End: to = last; break;
    case Qt::Key_PageUp: to = from - barSteps(); break;
    case Qt::Key_PageDown: to = from + barSteps(); break;
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Delete: enter = true; break;
    default: CanvasItem::keyPressEvent(e); return;
    }
    // The first arrow only shows where the keyboard is
    if (m_cursorShown && !enter) { m_cursor = std::clamp(to, 0, last); row = std::clamp(line, 0, int(m_rows.size()) - 1); }
    else m_cursor = from;
    m_cursorShown = true;
    pick(m_rows[size_t(row)]);
    if (enter) {
        Note n;
        const bool there = readStep(m_rows[size_t(row)].track, m_cursor, &n);
        if ((there || e->key() != Qt::Key_Delete) && setStep(row, m_cursor, !there)) {
            emit App::get().notesChanged(0);
            App::get().commit(QStringLiteral("Sequencer"));
        }
    }
    const double x = stepX(m_cursor), y = RULER_H + row * rowH();
    if (x - scrollX < HEADER_W) setScrollX(x - HEADER_W - 10);
    else if (x + stepW() - scrollX > width()) setScrollX(x + stepW() + 10 - width());
    if (y - scrollY < RULER_H) setScrollY(y - RULER_H);
    else if (y + rowH() - scrollY > height()) setScrollY(y + rowH() - height());
    tellCursor();
    update();
}

// "Kick, 5.2.1: on"
void SequencerView::tellCursor() {
    auto& a = App::get();
    Note n;
    const bool on = readStep(a.selectedTrack(), m_cursor, &n);
    QString name;
    int tick;
    {
        auto g = a.project().lock();
        const Track* t = a.project().track(a.selectedTrack());
        if (!t) return;
        name = pads::is(*t) ? QFileInfo(pads::path(*t, a.selectedPad())).completeBaseName() : t->name;
        tick = a.project().loopStart + m_cursor * TICKS_PER_STEP;
    }
    const int inBar = tick % barTicks(), beat = meter().pulseTicks();
    emit a.statusMessage(QStringLiteral("%1, %2.%3.%4: %5").arg(name).arg(tick / barTicks() + 1).arg(inBar / beat + 1).arg(inBar % beat / TICKS_PER_STEP + 1).arg(on ? QStringLiteral("on") : QStringLiteral("off")));
}

void SequencerView::canvasRelease(QMouseEvent*) {
    if (m_knob >= 0) {
        const bool pan = m_knob == 0;
        Gestures::instance().release(knobParam(m_knobTrack, m_knobKey, m_knob));
        m_knob = -1;
        emit App::get().projectChanged(); // the mixer follows
        App::get().commit(pan ? QStringLiteral("Pan") : QStringLiteral("Volume"));
        return;
    }
    if (m_reorder.track()) {
        if (const int track = m_reorder.track(); !m_reorder.release(trackPlaces())) App::get().pickTrack(track);
        update();
        return;
    }
    if (m_paintState >= 0 && m_changed) {
        emit App::get().notesChanged(0);
        App::get().commit(QStringLiteral("Sequencer"));
    }
    m_paintState = -1;
    m_paintRow = -1;
}

void SequencerView::canvasDoubleClick(QMouseEvent* e) {
    int row = rowAt(e->position().y());
    if (int kr = -1; knobAt(e->position(), &kr) >= 0) {
        // back to the default
        const bool pan = knobAt(e->position(), &kr) == 0;
        auto& a = App::get();
        { auto g = a.project().lock(); if (float* v = knobValue(m_rows[size_t(kr)].track, m_rows[size_t(kr)].key, pan ? 0 : 1)) *v = pan ? 0.f : 0.8f; }
        emit a.projectChanged();
        a.commit(pan ? QStringLiteral("Pan") : QStringLiteral("Volume"));
        return;
    }
    // Mute and Solo, clicked twice quickly, do not open the instrument
    const double x = e->position().x() - scrollX;
    if (row >= 0 && x < HEADER_W && !(m_rows[size_t(row)].first && x >= 16 && x < 60)) App::get().openInstrument(m_rows[size_t(row)].track);
}

bool SequencerView::canvasWheel(QWheelEvent* e) {
    // trackpads scroll; the mouse wheel over a step changes its velocity
    if (!e->pixelDelta().isNull() || e->phase() != Qt::NoScrollPhase || (e->modifiers() & Qt::ControlModifier)) return false;
    const QPointF pos = e->position() + QPointF(scrollX, scrollY);
    const int row = rowAt(pos.y());
    const int s = pos.x() < scrollX + HEADER_W ? -1 : stepAt(pos.x());
    if (row < 0 || s < 0 || (e->modifiers() & Qt::ShiftModifier)) return false;
    auto& a = App::get();
    bool changed = false;
    {
        auto g = a.project().lock();
        const int tick = a.project().loopStart + s * TICKS_PER_STEP;
        Clip* c = a.project().noteClipAt(m_rows[size_t(row)].track, tick);
        Pattern* p = c ? a.project().pattern(c->patternId) : nullptr;
        if (p) {
            const int local = localTick(*c, *p, tick);
            for (auto& n : p->notes)
                if (onStep(n, local, *p) && plays(m_rows[size_t(row)], n)) {
                    n.velocity = std::clamp(n.velocity + (e->angleDelta().y() > 0 ? 0.05f : -0.05f), 0.05f, 1.f);
                    changed = true;
                }
        }
    }
    if (!changed) return false;   // scroll instead
    update();
    emit stepsEdited();
    a.commit(QStringLiteral("Velocity"), true);
    return true;
}

} // namespace halfstar

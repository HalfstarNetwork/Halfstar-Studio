#include "SequencerView.h"
#include "core/App.h"
#include "ui/Icons.h"
#include "ui/TrackActions.h"
#include "ui/widgets/Meter.h"

#include <QFileInfo>
#include <QMenu>
#include <QPainter>
#include <QWheelEvent>

namespace halfstar {

static const int kRolls[] = { 1, 2, 3, 4, 6, 8 };

// Pattern position (ticks) of a project tick inside a clip
static int localTick(const Clip& c, const Pattern& p, int tick) {
    const int plen = std::max(TICKS_PER_STEP, p.length);
    return ((tick - c.start + c.offset) % plen + plen) % plen;
}

SequencerView::SequencerView(QQuickItem* parent) : CanvasItem(parent) {
    auto& a = App::get();
    connect(&a, &App::projectChanged, this, &SequencerView::reload);
    connect(&a, &App::notesChanged, this, [this] { update(); });
    connect(&a, &App::trackSelected, this, [this] { update(); emit sectionChanged(); });
    connect(&UiClock::instance(), &UiClock::tick, this, [this] { if (App::get().engine().isPlaying()) update(); });
    reload();
}

void SequencerView::reload() {
    std::vector<int> ids;
    {
        auto& p = App::get().project();
        auto g = p.lock();
        for (auto& t : p.tracks) if (t.isInstrument()) ids.push_back(t.id);
    }
    m_tracks = ids;
    contentChanged();
    emit sectionChanged();
}

int SequencerView::steps() const {
    auto& p = App::get().project();
    return std::clamp((p.loopEnd - p.loopStart) / TICKS_PER_STEP, 16, 256);
}

QSize SequencerView::contentSize() const {
    auto g = App::get().project().lock();
    return { int(stepX(steps())) + 12, RULER_H + int(m_tracks.size() + 1) * ROW_H + 8 };   // + the "Add track" row
}

QString SequencerView::sectionText() const {
    auto& p = App::get().project();
    auto g = p.lock();
    const int first = p.loopStart / TICKS_PER_BAR + 1;
    const int bars = std::max(1, (p.loopEnd - p.loopStart) / TICKS_PER_BAR);
    return bars == 1 ? QStringLiteral("Bar %1").arg(first) : QStringLiteral("Bars %1 – %2").arg(first).arg(first + bars - 1);
}
int SequencerView::lengthBars() const {
    auto& p = App::get().project();
    auto g = p.lock();
    return std::max(1, (p.loopEnd - p.loopStart) / TICKS_PER_BAR);
}
double SequencerView::swing() const {
    auto& a = App::get();
    auto g = a.project().lock();
    if (const Clip* c = a.project().noteClipAt(a.selectedTrack(), a.project().loopStart))
        if (const Pattern* pat = a.project().pattern(c->patternId)) return pat->swing;
    return 0;
}

void SequencerView::moveSection(int dir) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        const int len = a.project().loopEnd - a.project().loopStart;
        const int start = std::max(0, a.project().loopStart + dir * len);
        a.project().loopStart = start;
        a.project().loopEnd = start + len;
    }
    emit a.projectChanged();
}

void SequencerView::setLengthBars(int bars) {
    auto& a = App::get();
    { auto g = a.project().lock(); a.project().loopEnd = a.project().loopStart + std::max(1, bars) * TICKS_PER_BAR; }
    emit a.projectChanged();
    a.commit(QStringLiteral("Loop section"));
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
    int trackId = target >= 0 ? m_tracks[size_t(target)] : 0;
    for (const QString& it : items) {
        // several sounds on one row: the first replaces, the others make new tracks
        const int id = dropOnTrack(trackId, it);
        if (id) trackId = 0;
    }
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
        if (x >= stepX(s) - 2 && x < stepX(s) + STEP_W) return s;
    return -1;
}

int SequencerView::rowAt(double y) const {
    if (y < RULER_H) return -1;
    const int r = int((y - RULER_H) / ROW_H);
    return r < int(m_tracks.size()) ? r : -1;
}

bool SequencerView::setStep(int row, int step, bool on) {
    if (row < 0 || step < 0) return false;
    auto& a = App::get();
    const int trackId = m_tracks[size_t(row)];
    int clipId = 0;
    {
        auto g = a.project().lock();
        Clip* c = a.project().noteClipAt(trackId, a.project().loopStart + step * TICKS_PER_STEP);
        clipId = c ? c->id : 0;
    }
    if (!clipId) {
        if (!on) return false;
        clipId = a.clipForSection(trackId, true); // a new clip over the loop section
    }
    auto g = a.project().lock();
    Clip* c = a.project().clip(clipId);
    Pattern* p = c ? a.project().pattern(c->patternId) : nullptr;
    if (!p) return false;
    const int tick = a.project().loopStart + step * TICKS_PER_STEP;
    if (tick < c->start || tick >= c->start + c->length) return false;
    const int local = localTick(*c, *p, tick);
    auto& notes = p->notes;
    auto it = std::find_if(notes.begin(), notes.end(), [&](const Note& n) { return n.start == local; });
    if (on && it == notes.end()) {
        Note n;
        n.start = local;
        n.length = TICKS_PER_STEP;
        n.key = defaultKey(trackId);
        notes.push_back(n);
        return true;
    }
    if (!on && it != notes.end()) {
        notes.erase(std::remove_if(notes.begin(), notes.end(), [&](const Note& n) { return n.start == local; }), notes.end());
        return true;
    }
    return false;
}

void SequencerView::paintCanvas(QPainter& pa, const QRect& vis) {
    const auto& t = Theme::c();
    auto& a = App::get();
    pa.fillRect(vis, t.panel);
    pa.setRenderHint(QPainter::Antialiasing);
    {
        auto g = a.project().lock();
        Project& pr = a.project();
        const int n = steps();

        int playStep = -1;
        if (a.engine().isPlaying()) {
            const int pos = int(a.engine().positionTicks()) - pr.loopStart;
            if (pos >= 0 && pos < n * TICKS_PER_STEP) playStep = pos / TICKS_PER_STEP;
        }

        for (size_t row = 0; row < m_tracks.size(); ++row) {
            const Track* tr = pr.track(m_tracks[row]);
            if (!tr) continue;
            const qreal y = RULER_H + row * ROW_H;
            if (y + ROW_H < vis.top() || y > vis.bottom()) continue;
            if (tr->id == a.selectedTrack()) pa.fillRect(QRectF(HEADER_W, y, cw(), ROW_H), t.panelAlt);
            const QColor col = tr->color.isValid() ? tr->color : t.accent;
            for (int s = 0; s < n; ++s) {
                const int tick = pr.loopStart + s * TICKS_PER_STEP;
                const QRectF r(stepX(s), y + 4, STEP_W - 3, ROW_H - 8);
                if (r.right() < vis.left() || r.left() > vis.right()) continue;
                const Clip* c = pr.noteClipAt(tr->id, tick);
                const Pattern* p = c ? pr.pattern(c->patternId) : nullptr;
                const Note* on = nullptr;
                if (p) {
                    const int local = localTick(*c, *p, tick);
                    for (auto& note : p->notes) if (note.start == local) { on = &note; break; }
                }
                pa.setPen(Qt::NoPen);
                if (on) {
                    QColor cc = col;
                    cc.setAlphaF(0.5 + 0.5 * on->velocity);
                    pa.setBrush(cc);
                } else {
                    QColor off = (s / 4) % 2 == 0 ? t.stepOffAlt : t.stepOff;
                    if (!c) off.setAlphaF(0.55); // no clip there yet
                    pa.setBrush(off);
                }
                pa.drawRoundedRect(r, 4, 4);
                if (s == playStep) {
                    pa.setBrush(t.dark ? QColor(255, 255, 255, on ? 80 : 30) : QColor(0, 0, 0, on ? 40 : 20));
                    pa.drawRoundedRect(r, 4, 4);
                }
                if (on && on->roll > 1) {
                    pa.setBrush(QColor(0, 0, 0, 110));
                    const qreal w = (r.width() - 4) / on->roll;
                    for (int k = 0; k < on->roll; ++k)
                        pa.drawRect(QRectF(r.left() + 2 + k * w + 0.5, r.bottom() - 4, std::max(1.0, w - 1.5), 2));
                }
            }
            pa.setPen(QPen(t.border, 1));
            pa.drawLine(QPointF(HEADER_W, y + ROW_H - 0.5), QPointF(cw(), y + ROW_H - 0.5));
        }

        // Ruler: bars and beats of the loop section
        pa.fillRect(QRectF(vis.left(), scrollY, vis.width(), RULER_H), t.panel);
        pa.setPen(QPen(t.border, 1));
        pa.drawLine(QPointF(vis.left(), scrollY + RULER_H - 0.5), QPointF(vis.right(), scrollY + RULER_H - 0.5));
        QFont f = Theme::uiFont(8);
        pa.setFont(f);
        for (int s = 0; s < n; s += 4) {
            const int bar = (pr.loopStart + s * TICKS_PER_STEP) / TICKS_PER_BAR + 1;
            const int beat = s / 4 % 4 + 1;
            pa.setPen(beat == 1 ? t.text : t.textDim);
            pa.drawText(QRectF(stepX(s), scrollY + 2, STEP_W * 4, RULER_H - 4), Qt::AlignLeft | Qt::AlignVCenter,
                        beat == 1 ? QString::number(bar) : QStringLiteral("%1.%2").arg(bar).arg(beat));
        }

    }
    paintHeaders(pa);
}

// Track headers, pinned to the left edge of the view
void SequencerView::paintHeaders(QPainter& p) {
    const auto& t = Theme::c();
    auto& a = App::get();
    const qreal hx = scrollX;
    p.fillRect(QRectF(hx, scrollY, HEADER_W, height()), t.panel);
    auto g = a.project().lock();
    p.save();
    p.setClipRect(QRectF(hx, scrollY + RULER_H, HEADER_W, height() - RULER_H));
    for (size_t row = 0; row < m_tracks.size(); ++row) {
        const Track* tr = a.project().track(m_tracks[row]);
        if (!tr) continue;
        const QRectF r(hx, RULER_H + row * ROW_H, HEADER_W, ROW_H);
        const bool sel = a.selectedTrack() == tr->id;
        p.fillRect(r, sel ? t.panelAlt : t.panel);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(tr->color);
        p.drawRoundedRect(QRectF(r.left() + 6, r.top() + 6, 4, r.height() - 12), 2, 2);
        // mute
        const QRectF mute(r.left() + 16, r.center().y() - 11, 22, 22);
        if (tr->muted) { p.setBrush(QColor(0xff, 0xb3, 0x40)); p.drawRoundedRect(mute, 5, 5); }
        Icons::get(Icons::Id::Mute).paint(&p, mute.adjusted(4, 4, -4, -4).toRect(), Qt::AlignCenter,
                                          tr->muted ? QIcon::Active : QIcon::Normal);
        QFont f = Theme::uiFont(9.5, sel ? QFont::DemiBold : QFont::Normal);
        p.setFont(f);
        p.setPen(t.text);
        const QRectF text(r.left() + 46, r.top(), r.width() - 52, r.height());
        p.drawText(text, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(f).elidedText(tr->name, Qt::ElideRight, int(text.width()) - 58));
        p.setFont(Theme::uiFont(7.5));
        p.setPen(t.textDim);
        p.drawText(text.adjusted(0, 0, -4, 0), Qt::AlignVCenter | Qt::AlignRight, trackKindLabel(*tr));
        p.setPen(QPen(t.border, 1));
        p.drawLine(QPointF(r.left(), r.bottom() - 0.5), QPointF(r.right(), r.bottom() - 0.5));
    }
    // "Add track" row under the last track
    {
        const QRectF r(hx, RULER_H + m_tracks.size() * ROW_H, HEADER_W, ROW_H);
        const bool hot = m_dropRow == -2 || m_hoverAdd;
        if (hot) p.fillRect(r, t.hover);
        Icons::get(Icons::Id::Plus).paint(&p, QRect(int(r.left()) + 18, int(r.center().y()) - 7, 14, 14));
        p.setFont(Theme::uiFont(9.5));
        p.setPen(hot ? t.text : t.textDim);
        p.drawText(r.adjusted(42, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft,
                   m_dropRow == -2 ? QStringLiteral("Drop here for a new track") : QStringLiteral("Add track"));
    }
    p.restore();
    // drop target while dragging from the Browser
    if (m_dropRow >= 0) {
        const QRectF r(hx + 1, RULER_H + m_dropRow * ROW_H + 1, cw() - hx - 2, ROW_H - 2);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(t.accent, 2));
        p.setBrush(QColor(t.accent.red(), t.accent.green(), t.accent.blue(), 30));
        p.drawRoundedRect(r, 5, 5);
    }
    p.fillRect(QRectF(hx, scrollY, HEADER_W, RULER_H), t.panel);
    p.setPen(QPen(t.border, 1));
    p.drawLine(QPointF(hx, scrollY + RULER_H - 0.5), QPointF(hx + HEADER_W, scrollY + RULER_H - 0.5));
    p.drawLine(QPointF(hx + HEADER_W - 0.5, scrollY), QPointF(hx + HEADER_W - 0.5, scrollY + height()));
}

void SequencerView::canvasPress(QMouseEvent* e) {
    const QPointF pos = e->position();
    const int row = rowAt(pos.y());
    if (row < 0) {
        const double addTop = RULER_H + m_tracks.size() * ROW_H;
        if (pos.y() >= addTop && pos.y() < addTop + ROW_H && pos.x() < scrollX + HEADER_W) {
            QMenu m;
            fillAddTrackMenu(&m);
            m.exec(e->globalPosition().toPoint());
        }
        return;
    }
    auto& a = App::get();
    const int trackId = m_tracks[size_t(row)];
    a.selectTrack(trackId);
    if (pos.x() < scrollX + HEADER_W) {
        // header: mute toggle, or the track menu on right click
        if (e->button() == Qt::RightButton) { showTrackMenu(trackId, e->globalPosition().toPoint()); return; }
        if (pos.x() >= scrollX + 16 && pos.x() < scrollX + 38) {
            { auto g = a.project().lock(); if (Track* tr = a.project().track(trackId)) tr->muted = !tr->muted; }
            emit a.projectChanged();
            a.commit(QStringLiteral("Mute"));
        }
        return;
    }
    const int s = stepAt(pos.x());
    if (s < 0) return;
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
                if (n.start == local) {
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
            isOn = std::any_of(p->notes.begin(), p->notes.end(), [&](const Note& n) { return n.start == local; });
        }
    }
    m_paintRow = row;
    m_paintState = isOn ? 0 : 1;
    m_changed = setStep(row, s, m_paintState == 1);
    if (m_paintState == 1 && !a.engine().isPlaying()) {
        const int key = defaultKey(trackId);
        a.engine().liveNote(trackId, key, 0.8f, true);
        a.engine().liveNote(trackId, key, 0.f, false);
    }
    update();
}

void SequencerView::canvasMove(QMouseEvent* e) {
    const QPointF pos = e->position();
    const double addTop = RULER_H + m_tracks.size() * ROW_H;
    const bool overAdd = pos.y() >= addTop && pos.y() < addTop + ROW_H && pos.x() < scrollX + HEADER_W;
    if (overAdd != m_hoverAdd) { m_hoverAdd = overAdd; update(); }
    if (overAdd) { setCursor(Qt::PointingHandCursor); return; }
    setCursor(pos.x() < scrollX + HEADER_W || rowAt(pos.y()) < 0 ? Qt::ArrowCursor : Qt::PointingHandCursor);
    if (m_paintState < 0) return;
    m_changed |= setStep(m_paintRow, stepAt(pos.x()), m_paintState == 1);
    update();
}

void SequencerView::canvasRelease(QMouseEvent*) {
    if (m_paintState >= 0 && m_changed) {
        emit App::get().notesChanged(0);
        App::get().commit(QStringLiteral("Sequencer"));
    }
    m_paintState = -1;
    m_paintRow = -1;
}

void SequencerView::canvasDoubleClick(QMouseEvent* e) {
    const int row = rowAt(e->position().y());
    if (row >= 0 && e->position().x() < scrollX + HEADER_W) App::get().openInstrument(m_tracks[size_t(row)]);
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
        Clip* c = a.project().noteClipAt(m_tracks[size_t(row)], tick);
        Pattern* p = c ? a.project().pattern(c->patternId) : nullptr;
        if (p) {
            const int local = localTick(*c, *p, tick);
            for (auto& n : p->notes)
                if (n.start == local) {
                    n.velocity = std::clamp(n.velocity + (e->angleDelta().y() > 0 ? 0.05f : -0.05f), 0.05f, 1.f);
                    changed = true;
                }
        }
    }
    if (!changed) return false;   // scroll instead
    update();
    a.commit(QStringLiteral("Velocity"));
    return true;
}

} // namespace halfstar

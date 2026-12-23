#include "ArrangementView.h"
#include "core/Warp.h"
#include "ArrangementStyle.h"
#include "ClipController.h"
#include "audio/SampleAnalysis.h"
#include "core/App.h"
#include "core/NoteEffects.h"
#include "core/Groups.h"
#include "core/Layers.h"
#include "core/Arranging.h"
#include "core/AudioCuts.h"
#include "core/Automation.h"
#include "core/Takes.h"
#include "ui/BrowserPanel.h"
#include "ui/Icons.h"
#include "ui/TrackActions.h"
#include "ui/widgets/Meter.h"

#include <QFileInfo>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QSettings>
#include <QUrl>
#include <QWheelEvent>

namespace halfstar {

ArrangementView::ArrangementView(QQuickItem* parent) : CanvasItem(parent) {
    auto& a = App::get();
    connect(&a, &App::projectChanged, this, [this] { rebuildRows(); contentChanged(); syncLooping(); });
    connect(&a, &App::notesChanged, this, [this] { update(); });
    connect(&a, &App::trackSelected, this, [this] { update(); });
    connect(&a, &App::marksChanged, this, [this] { update(); });
    connect(&a, &App::clipSelected, this, [this] { update(); });
    connect(&a.engine(), &AudioEngine::transportChanged, this, [this] { update(); });
    connect(&UiClock::instance(), &UiClock::frame, this, &ArrangementView::followPlayhead);
    // What is recorded is drawn as it comes, ten times a second
    connect(&UiClock::instance(), &UiClock::frame, this, [this] {
        const auto& e = App::get().engine();
        if (!e.isRecording() || !e.recordedTracks() || !isVisible() || (m_drawnAt.isValid() && m_drawnAt.elapsed() < 100)) return;
        m_drawnAt.start();
        update();
    });
    laneScale = std::clamp(QSettings().value("arrangement/height", 1.0).toDouble(), 0.5, 4.0);
    m_follow = QSettings().value("arrangement/follow", true).toBool();
    rebuildRows();
    syncLooping();
}

void ArrangementView::syncLooping() {
    bool on;
    { auto g = App::get().project().lock(); on = App::get().project().looping; }
    if (on != m_looping) { m_looping = on; emit loopingChanged(); }
}

void ArrangementView::setLooping(bool on) {
    auto& a = App::get();
    { auto g = a.project().lock(); if (a.project().looping == on) return; a.project().looping = on; }
    emit a.projectChanged();
}

void ArrangementView::setTool(int t) { if (int(m_tool) != t) { m_tool = Tool(t); emit toolChanged(); } }
void ArrangementView::setSnapChoice(int s) { s = std::max(1, s); if (s != m_snap) { m_snap = s; emit snapChanged(); } }
// "Bar" and "Beat" are those of the song
int ArrangementView::snapTicks() const { return m_snap == TICKS_PER_BAR ? barTicks() : m_snap == PPQ ? meter().pulseTicks() : m_snap; }
int ArrangementView::snap(double tick) const { return int(std::floor(tick / snapTicks())) * snapTicks(); }

void ArrangementView::dragHover(qreal, qreal vy, bool active) {
    int t = -1;
    if (active) {
        const double y = vy + scrollY;
        if (vy >= headH()) {
            const int r = rowAt(y);
            t = r >= 0 && m_rows[size_t(r)].param.isEmpty() ? r : (r >= 0 ? -1 : -2);
        }
    }
    if (t != m_dropRow) { m_dropRow = t; update(); }
}

void ArrangementView::dropItems(const QStringList& items, qreal vx, qreal vy) {
    const double y = vy + scrollY;
    m_dropRow = -1;
    update();
    if (vy < headH()) return;
    const int r = rowAt(y);
    int trackId = 0;
    TrackKind kind = TrackKind::Audio;
    if (r >= 0) {
        if (!m_rows[size_t(r)].param.isEmpty()) return;
        auto g = App::get().project().lock();
        if (const Track* t = App::get().project().track(m_rows[size_t(r)].track)) { trackId = t->id; kind = t->kind; }
    }
    QStringList sounds;
    for (const QString& it : items) {
        if (isEffectItem(it)) { if (trackId) addEffectToTrack(trackId, it); }
        else if (isSoundItem(it) && (!trackId || kind == TrackKind::Audio)) sounds << it;   // audio clips
        else if (trackId && kind == TrackKind::Instrument) { dropOnTrack(trackId, it); trackId = 0; kind = TrackKind::Audio; }
        else if (isInstrumentItem(it) && !trackId) dropOnTrack(0, it);
    }
    if (!sounds.isEmpty()) dropFiles(sounds, vx, vy);
}

void ArrangementView::zoomed(Qt::Orientation o) {
    if (o != Qt::Vertical) return;
    rebuildRows();
    QSettings().setValue("arrangement/height", laneScale);
}

// The whole song in the width of the view
void ArrangementView::zoomToFit() {
    double end;
    { auto& p = App::get().project(); auto g = p.lock(); end = std::max(p.songLengthTicks(), 8 * barTicks()); }
    zoomBy(Qt::Horizontal, (width() - HEADER_W - 30) / end / pxPerTick, HEADER_W);
    setScrollX(0);
}

// The clips that are selected fill the view; again: as it was before
void ArrangementView::zoomToSelection() {
    auto& a = App::get();
    if (m_zoomedFrom.on && std::abs(pxPerTick - m_zoomedFrom.now) < 1e-9) {
        zoomBy(Qt::Horizontal, m_zoomedFrom.px / pxPerTick, HEADER_W);
        setScrollX(m_zoomedFrom.x);
        setScrollY(m_zoomedFrom.y);
        m_zoomedFrom.on = false;
        return;
    }
    int from, to;
    double top = 1e9;
    {
        auto g = a.project().lock();
        const auto& ids = a.selectedClips();
        if (ids.empty()) { from = a.project().loopStart; to = a.project().loopEnd; }
        else std::tie(from, to) = clips::range(a.project(), ids);
        for (const int id : ids) if (const Clip* c = a.project().clip(id)) if (const QRectF r = clipRect(*c); r.isValid()) top = std::min(top, r.top());
    }
    if (to <= from) return;
    m_zoomedFrom = { true, pxPerTick, 0, double(scrollX), double(scrollY) };
    zoomBy(Qt::Horizontal, (width() - HEADER_W - 60) / (to - from) / pxPerTick, HEADER_W);
    m_zoomedFrom.now = pxPerTick;
    setScrollX(xOf(from) - HEADER_W - 30);
    if (top < 1e9 && (top - scrollY < headH() || top - scrollY > height() - 60)) setScrollY(top - headH() - 20);
}

void ArrangementView::deleteAndClose() {
    editSelection(QStringLiteral("Delete and close the gap"), [](Project& p, const clips::Ids& ids) { clips::removeAndClose(p, ids); return clips::Ids {}; });
}

double ArrangementView::playheadContentX() const { return xOf(App::get().engine().shownTicks()); }

// Playing: the view turns the page when the playhead reaches the end of it
void ArrangementView::followPlayhead() {
    if (!m_follow || !App::get().engine().isPlaying() || m_drag != Drag::None) return;
    const double x = playheadContentX() - scrollX;
    if (x > width() - 20 || x < HEADER_W) setScrollX(playheadContentX() - HEADER_W - 40);
}
void ArrangementView::setFollow(bool on) {
    if (on == m_follow) return;
    m_follow = on;
    QSettings().setValue("arrangement/follow", on);
    emit followChanged();
}

void ArrangementView::rebuildRows() {
    m_rows.clear();
    auto& a = App::get();
    auto g = a.project().lock();
    const auto& words = a.project().lyrics;
    m_lyrics = std::any_of(words.begin(), words.end(), [](const LyricLine& l) { return l.sung(); });
    double y = headH();
    for (auto& t : a.project().tracks) {
        if (groups::hidden(a.project(), t.id)) continue;
        m_rows.push_back({ t.id, QString(), y, laneH() });
        y += laneH();
        for (const QString& param : t.automation) {
            m_rows.push_back({ t.id, param, y, autoH() });
            y += autoH();
        }
    }
    // The master has no clips: only its automation is shown, under the tracks
    for (const QString& param : a.project().master.automation) {
        m_rows.push_back({ MASTER_ID, param, y, autoH() });
        y += autoH();
    }
}

std::vector<TrackReorder::Slot> ArrangementView::trackPlaces() const {
    std::vector<TrackReorder::Slot> out;
    for (const Row& r : m_rows) {
        if (r.param.isEmpty()) out.push_back({ r.track, r.y, r.y + r.h });
        else if (r.track != MASTER_ID && !out.empty()) out.back().bottom = r.y + r.h;   // automation lanes go with their track
    }
    return out;
}

QSize ArrangementView::contentSize() const {
    auto& a = App::get();
    auto g = a.project().lock();
    const int len = std::max(a.project().songLengthTicks() + 16 * barTicks(), 64 * barTicks());
    const double bottom = m_rows.empty() ? headH() : m_rows.back().y + m_rows.back().h;
    return { int(xOf(len)), int(bottom) + laneH() };
}

int ArrangementView::rowAt(double y) const {
    for (size_t i = 0; i < m_rows.size(); ++i)
        if (y >= m_rows[i].y && y < m_rows[i].y + m_rows[i].h) return int(i);
    return -1;
}

static QPointF pointPlace(const ArrangementView& v, const QRectF& clip, const Clip& c, const AutoPoint& a) {
    const QRectF in = ClipPainter::automationArea(clip);
    return QPointF(v.xOf(c.start + a.tick - c.offset), in.bottom() - a.value * in.height());
}

int ArrangementView::pointAt(const Clip& c, const QPointF& pt) const {
    int best = -1;
    double nearest = 9;
    for (size_t i = 0; i < c.points.size(); ++i)
        if (const double d = QLineF(pointPlace(*this, clipRect(c), c, c.points[i]), pt).length(); d < nearest) { nearest = d; best = int(i); }
    return best;
}

int ArrangementView::bendAt(const Clip& c, const QPointF& pt) const {
    const ArrangementStyle style = ArrangementStyle::current();
    QPainter none;
    const ClipPainter painter(none, style, pxPerTick, [this](double tick) { return xOf(tick); });
    for (size_t i = 0; i + 1 < c.points.size(); ++i)
        if (QPointF h; painter.bendHandle(clipRect(c), c, i, &h) && QLineF(h, pt).length() < 7) return int(i);
    return -1;
}

// On the volume line of an audio clip, or on one of its points
bool ArrangementView::onLine(const Clip& c, const QPointF& pt) const {
    const QRectF r = clipRect(c);
    if (c.type != ClipType::Audio || c.points.empty() || !r.contains(pt) || fadeHandleAt(c, pt) || warpPointAt(c, pt) >= 0) return false;
    if (pointAt(c, pt) >= 0 || bendAt(c, pt) >= 0) return true;
    const float value = automation::valueAt(c.points, tickAt(pt.x()) - c.start + c.offset);
    return std::abs(pointPlace(*this, r, c, { 0, value }).y() - pt.y()) < 5;
}

int ArrangementView::magnet(double tick) const {
    const int grid = std::min(snapTicks(), meter().pulseTicks());     // points are finer than clips
    const int line = int(std::lround(tick / grid)) * grid;
    return std::abs(line - tick) * pxPerTick < 6 ? line : int(std::lround(tick));
}

void ArrangementView::editPoint(int clip, int point, const QString& label, const std::function<void(std::vector<AutoPoint>&, size_t)>& fn) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Clip* c = a.project().clip(clip);
        if (!c || point < 0 || point >= int(c->points.size())) return;
        fn(c->points, size_t(point));
    }
    a.notifyChanged(false);
    a.commit(label);
}

// Right-click on a point: its exact value, the way to the next one, delete
void ArrangementView::fillPointMenu(QMenu* menu, int clip, int point) {
    AutoPoint at;
    ParamInfo info;
    bool last = false, only = false;
    {
        auto g = App::get().project().lock();
        const Clip* c = App::get().project().clip(clip);
        if (!c || point < 0 || point >= int(c->points.size())) return;
        at = c->points[size_t(point)];
        last = point + 1 == int(c->points.size());
        only = c->points.size() == 1;
        info = c->type == ClipType::Audio ? cuts::lineInfo() : resolveParam(App::get().project(), c->paramId).info;
    }
    menu->addAction(QStringLiteral("Value: %1…").arg(menuText(info.format(info.toValue(at.value)))), this, [this, clip, point, at, info] {
        // Percentages are typed as they are shown
        const double scale = info.unit == QStringLiteral("%") ? 100 : 1;
        bool ok = false;
        const double v = QInputDialog::getDouble(nullptr, info.name, info.unit.isEmpty() ? QStringLiteral("Value:") : QStringLiteral("Value (%1):").arg(info.unit),
                                                 info.toValue(at.value) * scale, info.min * scale, info.max * scale, 3, &ok);
        if (ok) editPoint(clip, point, QStringLiteral("Automation value"), [&](std::vector<AutoPoint>& p, size_t i) { p[i].value = info.toNorm(float(v / scale)); });
    });
    if (!last) {
        menu->addSeparator();
        const auto way = [&](const QString& text, bool on, bool hold, float curve) {
            QAction* act = menu->addAction(text, this, [this, clip, point, hold, curve] {
                editPoint(clip, point, QStringLiteral("Automation shape"), [&](std::vector<AutoPoint>& p, size_t i) { p[i].hold = hold; p[i].curve = curve; });
            });
            act->setCheckable(true);
            act->setChecked(on);
        };
        way(QStringLiteral("Straight to the next point"), !at.hold && at.curve == 0.f, false, 0.f);
        way(QStringLiteral("Slow, then fast"), !at.hold && at.curve > 0.f, false, 0.5f);
        way(QStringLiteral("Fast, then slow"), !at.hold && at.curve < 0.f, false, -0.5f);
        way(QStringLiteral("Step: hold until the next point"), at.hold, true, 0.f);
    }
    menu->addSeparator();
    menu->addAction(Icons::get(Icons::Id::Trash), QStringLiteral("Delete this point"), this, [this, clip, point] {
        editPoint(clip, point, QStringLiteral("Delete automation point"), [](std::vector<AutoPoint>& p, size_t i) { p.erase(p.begin() + long(i)); });
    })->setEnabled(!only);
}

void ArrangementView::drawPointValue(QPainter& p, const Clip& c, size_t point) const {
    const ParamRef ref = resolveParam(App::get().project(), c.paramId);
    if (!ref.valid() || point >= c.points.size()) return;
    const QString text = ref.info.format(ref.info.toValue(c.points[point].value));
    const QPointF at = pointPlace(*this, clipRect(c), c, c.points[point]);
    p.setFont(Theme::uiFont(8, QFont::DemiBold));
    const double w = p.fontMetrics().horizontalAdvance(text) + 12;
    const double x = std::clamp(at.x() + 10, double(scrollX + HEADER_W + 2), std::max(double(scrollX + HEADER_W + 2), scrollX + width() - w - 2));
    const QRectF box(x, std::max(at.y() - 22, double(scrollY + headH() + 2)), w, 17);
    crisp::fill(p, box, Theme::c().menu);
    p.setPen(Theme::c().text);
    p.drawText(box, Qt::AlignCenter, text);
}

// 1 = fade in, 2 = fade out, 0 = none
// The handles are at the bottom of the clip
int ArrangementView::warpPointAt(const Clip& c, const QPointF& pt) const {
    const QRectF r = clipRect(c);
    if (c.type != ClipType::Audio || !c.tempoSync || !r.isValid() || pt.y() < r.bottom() - 10) return -1;
    int best = -1;
    double nearest = 6;
    for (size_t i = 0; i < c.warp.size(); ++i)
        if (const double d = std::abs(xOf(c.start + c.warp[i].tick - c.offset) - pt.x()); d < nearest) { nearest = d; best = int(i); }
    return best;
}

int ArrangementView::fadeHandleAt(const Clip& c, const QPointF& pt) const {
    const QRectF r = clipRect(c);
    if (!r.isValid() || r.width() < 24 || std::abs(pt.y() - (r.top() + ClipPainter::BAND_H + 4)) > 7) return 0;
    if (std::abs(pt.x() - (r.left() + std::max(c.fadeIn * pxPerTick, 4.0))) < 7) return 1;
    if (std::abs(pt.x() - (r.right() - std::max(c.fadeOut * pxPerTick, 4.0))) < 7) return 2;
    return 0;
}

int ArrangementView::rowOfClip(const Clip& c) const {
    for (size_t i = 0; i < m_rows.size(); ++i) {
        const Row& r = m_rows[i];
        if (r.track != c.track) continue;
        if (c.type == ClipType::Automation ? r.param == c.paramId : r.param.isEmpty()) return int(i);
    }
    return -1;
}

QRectF ArrangementView::clipRect(const Clip& c) const {
    const int row = rowOfClip(c);
    if (row < 0) return {};
    const Row& r = m_rows[size_t(row)];
    return QRectF(xOf(c.start), r.y + 1, std::max(4.0, c.length * pxPerTick), r.h - 2);
}

int ArrangementView::sourceLengthTicks(const Clip& c) const {
    SamplePtr s = SampleCache::instance().get(c.audioPath);
    if (!s) return c.length;
    if (c.tempoSync && c.sourceBpm > 1) return int(s->seconds() * c.sourceBpm / 60.0 * PPQ);
    const double from = c.start - c.offset;
    return int(App::get().project().tempoMap().after(from, s->seconds()) - from);
}

int ArrangementView::clipAt(const QPointF& pt, bool* nearRight, bool* nearLeft) const {
    auto& p = App::get().project();
    for (int i = int(p.clips.size()) - 1; i >= 0; --i) {
        const QRectF r = clipRect(p.clips[size_t(i)]);
        if (r.isValid() && r.contains(pt)) {
            if (nearLeft) *nearLeft = pt.x() < r.left() + std::min(6.0, r.width() / 4);
            if (nearRight) *nearRight = pt.x() > r.right() - std::min(8.0, r.width() / 3);
            return p.clips[size_t(i)].id;
        }
    }
    return -1;
}

void ArrangementView::drawClip(QPainter& p, const ArrangementStyle& style, const Clip& c, bool selected, const QRect& vis) {
    auto& pr = App::get().project();
    const QRectF exact = clipRect(c);
    if (!exact.isValid()) return;
    const QRectF r(std::round(exact.left()), exact.top(), std::max(3.0, std::round(exact.right()) - std::round(exact.left())), exact.height());
    const Track* tr = pr.track(c.track);
    const auto colors = style.clip(c.color.isValid() ? c.color : tr && tr->id != MASTER_ID && tr->color.isValid() ? tr->color : Theme::c().accent, c.muted || (tr && tr->muted));
    ClipPainter painter(p, style, pxPerTick, [this](double tick) { return xOf(tick); });
    QString title;
    switch (c.type) {
    case ClipType::Notes: {
        title = c.name.isEmpty() ? (tr ? tr->name : QString()) : c.name;
        if (const int links = m_patterns.value(c.patternId).second; links > 1) title += QStringLiteral("  ⟳%1").arg(links);
        if (c.transpose) title += QStringLiteral("  %1%2 st").arg(c.transpose > 0 ? QStringLiteral("+") : QString()).arg(c.transpose);
        break;
    }
    case ClipType::Audio: title = c.name.isEmpty() ? QFileInfo(c.audioPath).completeBaseName() : c.name; break;
    case ClipType::Automation: {
        const ParamRef ref = resolveParam(pr, c.paramId);
        title = ref.valid() ? ref.info.name : c.paramId;
        break;
    }
    }
    if (c.takes > 1) title += QStringLiteral("  · take %1/%2").arg(c.take + 1).arg(c.takes);
    if (c.muted) title.prepend(QStringLiteral("(muted) "));
    painter.frame(r, colors, title, selected, scrollX + HEADER_W + 5.0);
    if (c.type == ClipType::Notes) {
        if (const Pattern* pat = m_patterns.value(c.patternId).first) painter.notes(r, colors, c, *pat, vis);
    } else if (c.type == ClipType::Audio) {
        if (const SamplePtr sample = SampleCache::instance().shown(c.audioPath)) painter.audio(r, colors, c, sample->peaks, sourceLengthTicks(c), vis);
        painter.warpPoints(r, colors, c, selected || c.id == m_hoverClip);
        painter.fades(r, colors, c, selected || c.id == m_hoverClip);
        painter.automation(r, colors, c, selected || c.id == m_hoverClip, true);
    } else {
        painter.automation(r, colors, c, selected || c.id == m_hoverClip);
    }
}

void ArrangementView::drawHeader(QPainter& p, const ArrangementStyle& style, const Row& row, double hx) {
    const auto& t = Theme::c();
    auto& a = App::get();
    const Track* tr = a.project().track(row.track);
    if (!tr) return;
    const QRectF r(hx, row.y, HEADER_W, row.h);
    const bool sel = a.selectedTracks().count(tr->id) && row.param.isEmpty();
    p.setRenderHint(QPainter::Antialiasing, false);
    crisp::fill(p, r, sel ? style.headerSelected : style.header);
    crisp::fill(p, QRectF(hx, r.bottom() - 1, HEADER_W, 1), style.headerLine);
    const QColor own = tr->id == MASTER_ID ? Theme::c().accent : tr->color;     // the master has no colour
    const QColor color = tr->muted ? style.clip(own, true).band : own;
    if (!row.param.isEmpty()) {
        // Automation lane header
        const ParamRef ref = resolveParam(a.project(), row.param);
        crisp::fill(p, QRectF(hx, r.top(), 4, row.h - 1), color);
        p.setFont(Theme::uiFont(8));
        p.setPen(t.textDim);
        p.drawText(r.adjusted(34, 0, -26, 0), Qt::AlignVCenter | Qt::AlignLeft,
                   p.fontMetrics().elidedText((tr->id == MASTER_ID ? QStringLiteral("Master · ") : QString()) + (ref.valid() ? ref.info.name : row.param), Qt::ElideRight, HEADER_W - 62));
        Icons::get(Icons::Id::WinClose).paint(&p, QRect(int(hx) + HEADER_W - 21, int(r.center().y()) - 5, 10, 10));
        return;
    }
    // Number of the track on its colour, like the scribble strip of a console
    // The colour of the groups it is in runs along the edge
    const auto around = groups::parents(a.project(), tr->id);
    const double inset = 5.0 * double(std::min<size_t>(around.size(), 3));
    for (size_t i = 0; i < around.size() && i < 3; ++i) crisp::fill(p, QRectF(hx + 5.0 * double(i), r.top(), 5, row.h), a.project().track(around[i])->color);
    const QRectF tag(hx + inset, r.top(), 26 - inset, row.h - 1);
    crisp::fill(p, tag, color);
    p.setFont(Theme::uiFont(8, QFont::DemiBold));
    p.setPen(Theme::inkOn(color));
    if (tr->group) {
        const QPointF c = tag.center();     // points down when it is open
        const QPolygonF arrow = tr->folded ? QPolygonF { c + QPointF(-2.5, -4.5), c + QPointF(3.5, 0), c + QPointF(-2.5, 4.5) } : QPolygonF { c + QPointF(-4.5, -2.5), c + QPointF(4.5, -2.5), c + QPointF(0, 3.5) };
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(p.pen().color());
        p.drawPolygon(arrow);
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setBrush(Qt::NoBrush);
    } else {
        p.drawText(tag, Qt::AlignCenter, QString::number(a.project().trackNumber(tr->id)));
    }
    const double left = hx + 35;
    const bool canRecord = tr->kind == TrackKind::Audio && a.engine().recordArmed();
    double room = HEADER_W - 35 - 56 - (canRecord ? 21 : 0);
    p.setFont(Theme::uiFont(9.5, sel ? QFont::DemiBold : QFont::Medium));
    p.setPen(tr->muted ? t.textDim : t.text);
    const bool fader = row.h >= FADER_MIN_H, kind = !fader ? row.h >= 38 : row.h >= 68;   // what fits (the fader is drawn by TrackLevels)
    const double nameY = kind || fader ? r.top() + (fader ? 7 : 5) : r.top() + (row.h - 18) / 2.0;
    room -= paintTrackMarks(p, tr->id, left + room, nameY + 8.5);
    p.drawText(QRectF(left, nameY, room, 17), Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(tr->name, Qt::ElideRight, int(room)));
    p.setFont(Theme::uiFont(7.5));
    p.setPen(t.textDim);
    QString what = trackKindLabel(*tr);
    if (const int from = layers::source(a.project(), tr->id)) if (const Track* s = a.project().track(from)) what = QStringLiteral("Notes of %1").arg(s->name);
    if (const QString from = sourceName(a.project(), *tr); !from.isEmpty()) what = QStringLiteral("Records %1").arg(from);
    if (kind) p.drawText(QRectF(left, nameY + 17, room, 15), Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(what, Qt::ElideRight, int(room)));
    // M and S buttons
    const QString labels[] = { QStringLiteral("M"), QStringLiteral("S") };
    const bool states[] = { tr->muted, tr->solo };
    p.setFont(Theme::uiFont(7.5, QFont::DemiBold));
    for (int i = 0; i < 2; ++i) {
        const QRectF b = toggleRect(row, i, hx);
        const QColor on = i == 0 ? QColor(0xe9, 0xa8, 0x2c) : QColor(0x46, 0xa8, 0xe6);
        crisp::fill(p, b, states[i] ? on : t.control);
        p.setPen(states[i] ? QColor(0x15, 0x16, 0x19) : t.textDim);
        p.drawText(b, Qt::AlignCenter, labels[i]);
    }
    if (canRecord) {
        const QRectF b = toggleRect(row, -1, hx);
        const bool on = a.engine().isRecordedOn(tr->id);
        crisp::fill(p, b, on ? QColor(0xff, 0x45, 0x3a) : t.control);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(on ? QColor(Qt::white) : t.textDim);
        p.drawEllipse(b.center(), 3.2, 3.2);
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setBrush(Qt::NoBrush);
    }
}

// The lane of a group: what its tracks play, one thin line each. The lane of a layer: the clips it plays
void ArrangementView::drawGroupLane(QPainter& p, const Row& row, const QRect& vis) {
    const Project& pr = App::get().project();
    const Track* t = pr.track(row.track);
    const int from = t ? layers::source(pr, row.track) : 0;
    if (!t || (!t->group && !from)) return;
    std::vector<int> inside = from ? std::vector<int> { from } : groups::members(pr, row.track);
    std::erase_if(inside, [&](int id) { return pr.track(id)->group; });
    if (inside.empty()) return;
    const double step = std::min((row.h - 8.0) / double(inside.size()), 9.0), top = row.y + (row.h - 1 - step * double(inside.size())) / 2;
    for (const Clip& c : pr.clips) {
        if (c.type == ClipType::Automation || (from && c.type != ClipType::Notes)) continue;
        const auto it = std::find(inside.begin(), inside.end(), c.track);
        const double x = xOf(c.start), w = c.length * pxPerTick;
        if (it == inside.end() || x > vis.right() || x + w < vis.left()) continue;
        const Track* own = from ? t : pr.track(c.track);
        QColor col = c.color.isValid() && !from ? c.color : own->color;
        if (c.muted || own->muted) col.setAlpha(70);
        crisp::fill(p, QRectF(x + 1, top + step * double(it - inside.begin()), std::max(1.0, w - 2), std::max(1.0, step - 1.5)), col);
    }
}

// The clip that is being recorded
void ArrangementView::drawRecording(QPainter& p, const ArrangementStyle& style, const Row& row, const QRect& vis) {
    const auto peaks = App::get().engine().recordedNow(row.track);
    if (peaks.empty()) return;
    const double left = std::round(xOf(peaks.front().tick)), right = std::round(xOf(peaks.back().tick));
    const QRectF r(left, row.y + 1, std::max(3.0, right - left), row.h - 3);
    const auto colors = style.clip(QColor(226, 62, 62), false);
    ClipPainter(p, style, pxPerTick, [this](double tick) { return xOf(tick); }).frame(r, colors, QStringLiteral("Recording"), false, scrollX + HEADER_W + 5.0);
    // The loudest under each pixel
    const double top = r.top() + 16, half = (r.bottom() - top) / 2, mid = top + half;
    std::vector<QRectF> marks;
    for (size_t i = 0; i < peaks.size();) {
        const double x = std::floor(xOf(peaks[i].tick));
        float level = 0;
        for (; i < peaks.size() && std::floor(xOf(peaks[i].tick)) == x; ++i) level = std::max(level, peaks[i].level);
        const double next = i < peaks.size() ? std::floor(xOf(peaks[i].tick)) : x + 1;
        if (next < vis.left() || x > vis.right()) continue;
        const double y = std::max(0.5, std::min(1.0, double(level)) * (half - 1));
        marks.emplace_back(x, mid - y, std::max(1.0, next - x), 2 * y);
    }
    crisp::fill(p, marks, colors.content);
}

void ArrangementView::paintCanvas(QPainter& p, const QRect& vis) {
    const auto& t = Theme::c();
    auto& a = App::get();
    auto g = a.project().lock();
    Project& pr = a.project();

    const ArrangementStyle style = ArrangementStyle::current();
    p.setRenderHint(QPainter::Antialiasing, false);

    // Timeline: bars in groups of four, as songs are built
    crisp::fill(p, vis, style.lane);
    const int group = 4 * barTicks();
    const double bottom = rowsBottom();
    for (int tick = std::max(0, int(tickAt(vis.left())) / group) * group; xOf(tick) < vis.right(); tick += group)
        if (tick / group % 2) crisp::fill(p, QRectF(xOf(tick), vis.top(), group * pxPerTick, vis.height()), style.laneShade);
    for (const Row& row : m_rows)
        if (row.param.isEmpty() && row.track == a.selectedTrack()) crisp::fill(p, QRectF(HEADER_W, row.y, cw() - HEADER_W, row.h), style.laneSelected);
    const int beat = meter().pulseTicks();
    const bool beats = pxPerTick * beat >= 14, bars = pxPerTick * barTicks() >= 10;
    for (int tick = std::max(0, int(tickAt(vis.left())) / beat) * beat; xOf(tick) < vis.right() + 1; tick += beats ? beat : barTicks()) {
        if (!beats) tick = tick / barTicks() * barTicks();
        const bool bar = tick % barTicks() == 0, four = tick % group == 0;
        if (bar && !four && !bars) continue;
        crisp::fill(p, QRectF(std::round(xOf(tick)), headH(), 1, ch()), four ? style.lineGroup : bar ? style.lineBar : style.lineBeat);
    }
    for (const Row& row : m_rows) if (row.param.isEmpty()) { drawGroupLane(p, row, vis); pr.letSoundPass(); }
    for (const Row& row : m_rows) crisp::fill(p, QRectF(HEADER_W, row.y + row.h - 1, cw() - HEADER_W, 1), style.lineLane);
    // Clips
    m_patterns.clear();
    m_patterns.reserve(qsizetype(pr.patterns.size()));
    for (const Pattern& pattern : pr.patterns) m_patterns.insert(pattern.id, { &pattern, 0 });
    for (const auto& c : pr.clips) if (c.type == ClipType::Notes) if (const auto it = m_patterns.find(c.patternId); it != m_patterns.end()) ++it->second;
    for (auto& c : pr.clips) {
        pr.letSoundPass();
        const QRectF r = clipRect(c);
        if (r.isValid() && r.intersects(vis)) drawClip(p, style, c, a.selectedClips().count(c.id) > 0, vis);
    }
    if (a.engine().isRecording())
        for (const Row& row : m_rows) if (row.param.isEmpty() && a.engine().isRecordedOn(row.track)) drawRecording(p, style, row, vis);
    if (m_drag == Drag::AutoPoint && m_dragPoint >= 0)
        if (const Clip* c = pr.clip(m_dragClip)) drawPointValue(p, *c, size_t(m_dragPoint));
    // What the loop leaves out steps back a little
    if (pr.looping) {
        crisp::fill(p, QRectF(HEADER_W, headH(), std::max(0.0, xOf(pr.loopStart) - HEADER_W), ch()), style.outside);
        crisp::fill(p, QRectF(xOf(pr.loopEnd), headH(), cw(), ch()), style.outside);
    }

    if (m_drag == Drag::Band) {
        const QRectF box = QRectF(m_pressPos, m_bandPos).normalized();
        crisp::fill(p, box, QColor(t.accent.red(), t.accent.green(), t.accent.blue(), 38));
        p.setPen(QPen(t.accent, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(box);
    }

    // Ruler (pinned to the top): the loop section is a tinted range with a handle at each end
    const int ry = scrollY;
    const double barsTop = ry + SECTION_H;
    crisp::fill(p, QRectF(vis.left(), ry, vis.width() + 1, RULER_H), style.ruler);
    {
        const double x0 = std::round(xOf(pr.loopStart)), x1 = std::round(xOf(pr.loopEnd));
        const QColor edge = pr.looping ? style.loopEdge : style.rulerDim;
        QColor fill = pr.looping ? style.loopFill : style.rulerDim;
        if (!pr.looping) fill.setAlpha(36);
        crisp::fill(p, QRectF(x0, barsTop, x1 - x0, RULER_H - SECTION_H), fill);
        crisp::fill(p, QRectF(x0, ry + RULER_H - 4, x1 - x0, 3), edge);
        crisp::fill(p, QRectF(x0, barsTop, 2, RULER_H - SECTION_H), edge);
        crisp::fill(p, QRectF(x1 - 2, barsTop, 2, RULER_H - SECTION_H), edge);
    }
    crisp::fill(p, QRectF(vis.left(), ry + RULER_H - 1, vis.width() + 1, 1), t.border);
    const double barW = pxPerTick * barTicks();
    const int barStep = barW < 12 ? 16 : barW < 24 ? 8 : barW < 44 ? 4 : 1;
    for (int bar = std::max(0, int(tickAt(vis.left() - 60)) / barTicks()) / barStep * barStep; xOf(bar * barTicks()) < vis.right(); bar += barStep) {
        const double x = std::round(xOf(bar * barTicks()));
        const bool four = bar % 4 == 0;
        crisp::fill(p, QRectF(x, ry + RULER_H - (four ? 14 : 8), 1, four ? 13 : 7), style.lineGroup);
        p.setFont(Theme::uiFont(8, four ? QFont::DemiBold : QFont::Normal));
        p.setPen(four ? style.rulerText : style.rulerDim);
        p.drawText(QPointF(x + 5, barsTop + 15), QString::number(bar + 1));
    }
    p.save();
    drawTempos(p, vis);
    p.restore();
    drawSections(p, vis);
    if (m_lyrics) drawLyrics(p, vis);

    // Track headers (pinned to the left)
    const int hx = scrollX;
    for (const Row& row : m_rows)
        if (QRectF(hx, row.y, HEADER_W, row.h).intersects(vis)) { drawHeader(p, style, row, hx); pr.letSoundPass(); }
    {
        crisp::fill(p, QRectF(hx, bottom, HEADER_W, ch() - bottom), t.panel);
        // "Add track" row under the last track
        const QRectF add(hx, bottom, HEADER_W, ADD_H);
        const bool hot = m_dropRow == -2 || m_hoverAdd;
        if (hot) crisp::fill(p, add, t.hover);
        Icons::get(Icons::Id::Plus).paint(&p, QRect(int(add.left()) + 12, int(add.center().y()) - 7, 14, 14));
        p.setFont(Theme::uiFont(9.5));
        p.setPen(hot ? t.text : t.textDim);
        p.drawText(add.adjusted(34, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft,
                   m_dropRow == -2 ? QStringLiteral("Drop here for a new track") : QStringLiteral("Add track"));
    }
    m_reorder.paint(p, QRectF(hx, vis.top(), HEADER_W, vis.height()), trackPlaces());
    if (m_dropRow >= 0 && m_dropRow < int(m_rows.size())) {
        const Row& row = m_rows[size_t(m_dropRow)];
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(t.accent, 2));
        p.setBrush(QColor(t.accent.red(), t.accent.green(), t.accent.blue(), 30));
        p.drawRoundedRect(QRectF(hx + 1, row.y + 1, cw() - hx - 2, row.h - 2), 5, 5);
        p.setRenderHint(QPainter::Antialiasing, false);
    }
    crisp::fill(p, QRectF(hx, ry, HEADER_W, headH()), t.panel);
    crisp::fill(p, QRectF(hx, ry + headH() - 1, HEADER_W, 1), t.border);
    crisp::fill(p, QRectF(hx + HEADER_W - 1, ry, 1, ch()), t.border);
    if (m_rows.empty()) {
        p.setPen(t.textDim);
        p.drawText(QRectF(hx + HEADER_W + 20, ry + headH() + 20, 520, 60), Qt::AlignLeft | Qt::TextWordWrap,
                   QStringLiteral("No track yet. Click “Add track”, or drag sounds and instruments from the Browser here."));
    }
}

// ---------------------------------------------------------------------------
// Song sections
// ---------------------------------------------------------------------------
void ArrangementView::drawSections(QPainter& p, const QRect& vis) {
    const auto& t = Theme::c();
    const Project& pr = App::get().project();
    const int ry = scrollY;
    p.setPen(t.border);
    crisp::line(p, QPointF(vis.left(), ry + SECTION_H - 0.5), QPointF(vis.right(), ry + SECTION_H - 0.5));
    if (pr.markers.empty()) {
        p.setPen(t.textDim);
        p.drawText(QRectF(scrollX + HEADER_W + 8, ry, 400, SECTION_H), Qt::AlignVCenter | Qt::AlignLeft,
                   QStringLiteral("Click here to name the parts of the song: Intro, Verse, Drop…"));
        return;
    }
    QFont f = Theme::uiFont(7.5, QFont::DemiBold);
    p.setFont(f);
    p.setRenderHint(QPainter::Antialiasing);
    for (const auto& m : pr.markers) {
        const auto range = arranging::sectionAt(pr, m.tick);
        const QRectF r(std::round(xOf(range.start)), ry + 1, std::round((range.end - range.start) * pxPerTick) - 1, SECTION_H - 3);
        if (!r.intersects(vis)) continue;
        const QColor col = arranging::sectionColor(m.name);
        crisp::fill(p, r, col);
        p.setPen(Theme::inkOn(col));
        // the name stays readable when the start of a long section is scrolled away
        const double left = std::max(r.left() + 7, double(scrollX + HEADER_W + 6));
        if (r.right() - left > 14)
            p.drawText(QRectF(left, r.top(), r.right() - left - 2, r.height()), Qt::AlignVCenter | Qt::AlignLeft,
                       p.fontMetrics().elidedText(m.name, Qt::ElideRight, int(r.right() - left - 2)));
    }
    p.setRenderHint(QPainter::Antialiasing, false);
}

// Changes of tempo, after the number of their bar
void ArrangementView::drawTempos(QPainter& p, const QRect& vis) {
    const Project& pr = App::get().project();
    if (pr.tempos.empty()) return;
    const auto& t = Theme::c();
    const double top = scrollY + SECTION_H;
    const QFont small = Theme::uiFont(7.5, QFont::DemiBold);
    p.setFont(small);
    const QFontMetrics fm(small), numbers(Theme::uiFont(8, QFont::DemiBold));
    std::vector<TempoPoint> all = pr.tempos;
    if (all.front().tick > 0) all.insert(all.begin(), { 0, pr.bpm, false });
    for (size_t i = 0; i < all.size(); ++i) {
        const double x = std::round(xOf(all[i].tick)), next = i + 1 < all.size() ? xOf(all[i + 1].tick) : 1e9;
        const QString text = QString::number(std::round(all[i].bpm * 10) / 10) + QStringLiteral(" BPM") + (all[i].glide && i + 1 < all.size() ? QStringLiteral(" →") : QString());
        const QRectF r(x + 9 + numbers.horizontalAdvance(QString::number(all[i].tick / barTicks() + 1)), top + 3, fm.horizontalAdvance(text) + 10, 14);
        if (r.left() > vis.right() || r.right() < vis.left()) continue;
        crisp::fill(p, QRectF(x, top, 2, RULER_H - SECTION_H - 4), t.accent);
        if (r.right() > next) continue;         // no room: the mark is enough
        QColor back = t.accent;
        back.setAlpha(t.dark ? 70 : 40);
        crisp::fill(p, r, ArrangementStyle::current().ruler);       // over the numbers of the next bars
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(back);
        p.drawRoundedRect(r, 4, 4);
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setPen(t.text);
        p.drawText(r, Qt::AlignCenter, text);
    }
}

void ArrangementView::fillTempoMenu(QMenu* menu, int tick) {
    auto& a = App::get();
    TempoPoint here;
    bool changes = false, last = true;
    {
        auto g = a.project().lock();
        const auto& all = a.project().tempos;
        here = { tick, a.project().tempoAt(tick), false };
        for (const TempoPoint& t : all) if (t.tick == tick) { here = t; changes = true; last = &t == &all.back(); }
    }
    const int bar = tick / barTicks() + 1;
    menu->addAction(changes ? QStringLiteral("Change the tempo of bar %1…").arg(bar) : QStringLiteral("New tempo from bar %1…").arg(bar), this, [this, here, bar] {
        bool ok = false;
        const double bpm = QInputDialog::getDouble(nullptr, QStringLiteral("Tempo"), QStringLiteral("BPM from bar %1:").arg(bar), here.bpm, 40, 300, 1, &ok);
        if (ok) editTempo(QStringLiteral("Tempo change"), [=](Project& p) { p.addTempo({ here.tick, bpm, here.glide }); });
    });
    if (!changes) return;
    QAction* glide = menu->addAction(last ? QStringLiteral("Glide to the next tempo (there is none yet)") : QStringLiteral("Glide to the next tempo"), this, [this, here] {
        editTempo(QStringLiteral("Tempo glide"), [here](Project& p) { p.addTempo({ here.tick, here.bpm, !here.glide }); });
    });
    glide->setCheckable(true);
    glide->setChecked(here.glide);
    glide->setEnabled(!last);
    menu->addAction(QStringLiteral("Remove this tempo change"), this, [this, tick] {
        editTempo(QStringLiteral("Remove tempo change"), [tick](Project& p) { std::erase_if(p.tempos, [tick](const TempoPoint& t) { return t.tick == tick; }); });
    });
}

void ArrangementView::editTempo(const QString& label, const std::function<void(Project&)>& fn) {
    auto& a = App::get();
    { auto g = a.project().lock(); fn(a.project()); }
    a.engine().syncRuntime();       // loops are stretched to it
    a.notifyChanged(true);
    a.commit(label);
}

void ArrangementView::fillSectionNames(QMenu* menu, const std::function<void(const QString&)>& pick) {
    for (const QString& n : arranging::sectionNames()) menu->addAction(n, [pick, n] { pick(n); });
    menu->addSeparator();
    menu->addAction(QStringLiteral("Other name…"), [pick] {
        bool ok = false;
        const QString n = QInputDialog::getText(nullptr, QStringLiteral("Song section"), QStringLiteral("Name:"), QLineEdit::Normal, {}, &ok);
        if (ok && !n.trimmed().isEmpty()) pick(n.trimmed());
    });
}

void ArrangementView::addSection(int tick, const QString& name) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        std::erase_if(a.project().markers, [tick](const Marker& m) { return m.tick == tick; });
        a.project().markers.push_back({ tick, name });
        a.project().sortMarkers();
    }
    emit a.projectChanged();
    a.commit(QStringLiteral("Section: %1").arg(name));
}

void ArrangementView::sectionContextMenu(int tick, const QPoint& globalPos) {
    auto& a = App::get();
    arranging::SectionRange r;
    QString name;
    {
        auto g = a.project().lock();
        r = arranging::sectionAt(a.project(), tick);
        if (r.index >= 0 && tick >= r.end) r.index = -1;
        if (r.index >= 0) name = a.project().markers[size_t(r.index)].name;
    }
    const int bar = tick / barTicks() * barTicks();
    QMenu m;
    if (r.index < 0) {
        fillSectionNames(&m, [this, bar](const QString& n) { addSection(bar, n); });
    } else {
        if (bar != r.start) fillSectionNames(m.addMenu(QStringLiteral("New section at bar %1").arg(bar / barTicks() + 1)),
                                             [this, bar](const QString& n) { addSection(bar, n); });
        fillSectionNames(m.addMenu(QStringLiteral("Rename “%1”").arg(menuText(name))), [this, r](const QString& n) { addSection(r.start, n); });
        m.addSeparator();
        m.addAction(QStringLiteral("Duplicate this part of the song"), [this, r] {
            editTime(QStringLiteral("Duplicate section"), [r](Project& p) { arranging::duplicateTime(p, r.start, r.end); });
        });
        m.addAction(QStringLiteral("Delete this part of the song"), [this, r] {
            editTime(QStringLiteral("Delete section"), [r](Project& p) { arranging::removeTime(p, r.start, r.end); });
        });
        m.addAction(QStringLiteral("Remove the name only"), [this, r] {
            editTime(QStringLiteral("Remove section name"), [r](Project& p) { p.markers.erase(p.markers.begin() + r.index); });
        });
    }
    m.exec(globalPos);
}

void ArrangementView::editTime(const QString& label, const std::function<void(Project&)>& fn) {
    auto& a = App::get();
    { auto g = a.project().lock(); fn(a.project()); }
    a.notifyChanged(true);
    a.commit(label);
}

void ArrangementView::duplicateSection() {
    editTime(QStringLiteral("Duplicate section"), [](Project& p) {
        const int length = p.loopEnd - p.loopStart;
        arranging::duplicateTime(p, p.loopStart, p.loopEnd);
        // the copy becomes the loop section, ready to be changed (or duplicated again)
        p.loopStart += length;
        p.loopEnd += length;
    });
}

// "Song" button: edits that apply to every track at once
void ArrangementView::showSectionMenu() {
    auto& a = App::get();
    int start, end;
    { auto g = a.project().lock(); start = a.project().loopStart; end = a.project().loopEnd; }
    const QString bars = QStringLiteral("bars %1 – %2").arg(start / barTicks() + 1).arg(end / barTicks());
    QMenu m;
    m.addAction(QStringLiteral("Duplicate %1").arg(bars), this, [this] { duplicateSection(); });
    m.addAction(QStringLiteral("Insert empty bars before %1").arg(start / barTicks() + 1), this, [this, start, end] {
        editTime(QStringLiteral("Insert bars"), [start, end](Project& p) { arranging::insertTime(p, start, end - start); });
    });
    m.addAction(QStringLiteral("Delete %1").arg(bars), this, [this, start, end] {
        editTime(QStringLiteral("Delete bars"), [start, end](Project& p) { arranging::removeTime(p, start, end); });
    });
    m.addSeparator();
    fillTempoMenu(m.addMenu(QStringLiteral("Tempo")), start);
    fillSectionNames(m.addMenu(QStringLiteral("Name %1").arg(bars)), [this, start](const QString& n) { addSection(start, n); });
    m.exec(QCursor::pos());
}

// Runs an edit on the picked clips; it may return others to pick
void ArrangementView::editSelection(const QString& label, const std::function<clips::Ids(Project&, const clips::Ids&)>& fn) {
    auto& a = App::get();
    const clips::Ids ids = a.selectedClips();
    if (ids.empty()) return;
    clips::Ids now;
    { auto g = a.project().lock(); now = fn(a.project(), ids); }
    a.selectClips(now);
    a.notifyChanged(true);
    a.commit(label);
}

void ArrangementView::duplicateSelected(bool linked) {
    editSelection(linked ? QStringLiteral("Duplicate clips (linked)") : QStringLiteral("Duplicate clips"), [linked](Project& p, const clips::Ids& ids) {
        const auto [from, to] = clips::range(p, ids);
        return clips::duplicate(p, ids, to - from, linked);
    });
}

void ArrangementView::deleteSelected() {
    editSelection(QStringLiteral("Delete clips"), [](Project& p, const clips::Ids& ids) { clips::remove(p, ids); return clips::Ids {}; });
}

void ArrangementView::copySelected(bool cut) {
    auto& a = App::get();
    if (a.selectedClips().empty()) return;
    { auto g = a.project().lock(); m_clipboard = clips::copy(a.project(), a.selectedClips()); }
    emit a.statusMessage(QStringLiteral("%1 %2. Ctrl+V pastes at the playhead.").arg(m_clipboard.clips.size()).arg(m_clipboard.clips.size() > 1 ? "clips copied" : "clip copied"));
    if (cut) deleteSelected();
}

void ArrangementView::paste() {
    auto& a = App::get();
    if (m_clipboard.clips.empty()) return;
    const int at = std::max(0, snap(a.engine().positionTicks() + 1));
    clips::Ids ids;
    { auto g = a.project().lock(); ids = clips::paste(a.project(), m_clipboard, at); }
    if (ids.empty()) return;
    a.selectClips(ids);
    a.notifyChanged(true);
    a.commit(QStringLiteral("Paste clips"));
}

void ArrangementView::splitAtPlayhead() {
    const int at = int(App::get().engine().positionTicks());
    editSelection(QStringLiteral("Split clips"), [at](Project& p, const clips::Ids& ids) {
        clips::Ids out = ids;
        for (const int id : ids) if (const int right = clips::split(p, id, at)) out.insert(right);
        return out;
    });
}

void ArrangementView::nudge(int ticks) {
    editSelection(QStringLiteral("Move clips"), [ticks](Project& p, const clips::Ids& ids) {
        std::vector<Clip> from;
        for (const int id : ids) if (const Clip* c = p.clip(id)) from.push_back(*c);
        clips::move(p, from, ticks, 0);
        return ids;
    });
}

void ArrangementView::goToClip(int along, int down) {
    auto& a = App::get();
    int found = 0, track = 0;
    QRectF place;
    QString said;
    {
        auto g = a.project().lock();
        const Project& p = a.project();
        const Clip* from = a.project().clip(a.selectedClip());
        const int row = from ? rowOfClip(*from) : -1;
        const Clip* best = nullptr;
        // The nearest one that way; without any clip to start from, the first one of the song
        const auto key = [&](const Clip& c) -> std::pair<int, int> {
            const int r = rowOfClip(c);
            if (r < 0) return { -1, 0 };
            if (row < 0) return { r, c.start };
            if (along) return r == row && (c.start - from->start) * along > 0 ? std::pair(0, (c.start - from->start) * along) : std::pair(-1, 0);
            if ((r - row) * down <= 0) return { -1, 0 };
            return { (r - row) * down, std::max({ 0, c.start - from->start, from->start - (c.start + c.length - 1) }) };
        };
        std::pair<int, int> least;
        for (const Clip& c : p.clips) if (const auto k = key(c); k.first >= 0 && (!best || k < least)) { best = &c; least = k; }
        if (!best) return;
        found = best->id;
        track = best->track;
        place = clipRect(*best);
        const Track* t = p.track(track);
        const int bars = (best->length + barTicks() - 1) / barTicks();
        const Pattern* pat = best->type == ClipType::Notes ? p.pattern(best->patternId) : nullptr;
        const QString kind = best->type == ClipType::Automation ? QStringLiteral("automation") : best->type == ClipType::Audio ? QStringLiteral("audio") : QStringLiteral("%1 notes").arg(pat ? int(pat->notes.size()) : 0);
        said = QStringLiteral("%1, bar %2, %3 %4, %5%6").arg(t ? t->name : QString()).arg(best->start / barTicks() + 1).arg(bars).arg(bars == 1 ? QStringLiteral("bar") : QStringLiteral("bars"), kind, best->muted ? QStringLiteral(", muted") : QString());
    }
    a.selectTrack(track);
    a.selectClip(found);
    if (place.left() - scrollX < HEADER_W || place.left() - scrollX > width() - 40) setScrollX(place.left() - HEADER_W - 30);
    if (place.top() - scrollY < headH()) setScrollY(place.top() - headH());
    else if (place.bottom() - scrollY > height()) setScrollY(place.bottom() - height());
    emit a.statusMessage(said);
}

void ArrangementView::toggleMute() {
    editSelection(QStringLiteral("Mute clips"), [](Project& p, const clips::Ids& ids) {
        const bool on = std::any_of(ids.begin(), ids.end(), [&](int id) { const Clip* c = p.clip(id); return c && !c->muted; });
        for (const int id : ids) if (Clip* c = p.clip(id)) c->muted = on;
        return ids;
    });
}

void ArrangementView::selectAll() {
    auto& a = App::get();
    clips::Ids ids;
    { auto g = a.project().lock(); for (const auto& c : a.project().clips) ids.insert(c.id); }
    a.selectClips(ids);
}

void ArrangementView::canvasPress(QMouseEvent* e) {
    auto& a = App::get();
    const QPointF pt = e->position();
    m_pressPos = pt;
    m_changed = m_copying = false;

    // Ruler: playhead (top) or loop section (bottom band, or Shift+drag)
    if (pt.y() < scrollY + SECTION_H && pt.x() > scrollX + HEADER_W) {
        // Song sections: click loops the section (the Sequencer shows it), empty space adds one
        const int bar = std::max(0, int(std::floor(tickAt(pt.x()) / barTicks())) * barTicks());
        if (e->button() != Qt::LeftButton) return;
        arranging::SectionRange r;
        {
            auto g = a.project().lock();
            r = arranging::sectionAt(a.project(), int(tickAt(pt.x())));
            if (r.index >= 0 && tickAt(pt.x()) >= r.end) r.index = -1; // past the end of the song: a new section
            if (r.index >= 0) { a.project().loopStart = r.start; a.project().loopEnd = std::max(r.end, r.start + barTicks()); }
        }
        if (r.index < 0) { sectionContextMenu(bar, e->globalPosition().toPoint()); return; }
        if (!a.engine().isPlaying()) a.engine().setPosition(r.start);
        emit a.projectChanged();
        a.commit(QStringLiteral("Loop section"));
        return;
    }
    if (pt.y() < scrollY + RULER_H && pt.x() > scrollX + HEADER_W) {
        if (e->button() != Qt::LeftButton) return;
        const int tick = std::max(0, snap(tickAt(pt.x())));
        if (pt.y() > scrollY + RULER_H - 11 || (e->modifiers() & Qt::ShiftModifier)) {
            m_drag = Drag::Loop;
            m_loopAnchor = std::max(0, int(std::floor(tickAt(pt.x()) / barTicks())) * barTicks());
            {
                auto g = a.project().lock();
                a.project().loopStart = m_loopAnchor;
                a.project().loopEnd = m_loopAnchor + barTicks();
            }
            m_changed = true;
            emit a.projectChanged();
            return;
        }
        m_drag = Drag::Seek;
        a.engine().setPosition(tick);
        update();
        return;
    }

    if (inLyrics(pt)) { pressLyrics(e); return; }
    if (pt.y() < scrollY + headH()) return;     // left of the ruler: the tracks that are scrolled under it are not there

    const int rowIdx = rowAt(pt.y());
    // Track headers
    if (pt.x() < scrollX + HEADER_W) {
        if (rowIdx < 0) {
            if (e->button() == Qt::LeftButton && pt.y() >= rowsBottom() && pt.y() < rowsBottom() + ADD_H) {
                QMenu m;
                fillAddTrackMenu(&m);
                m.exec(e->globalPosition().toPoint());
            }
            return;
        }
        const Row row = m_rows[size_t(rowIdx)];
        if (e->button() != Qt::LeftButton || !(e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) a.selectTrack(row.track);
        if (e->button() != Qt::LeftButton) return;
        if (!row.param.isEmpty()) {
            if (pt.x() > scrollX + HEADER_W - 24) {
                // Remove the automation lane and its clips
                {
                    auto g = a.project().lock();
                    if (Track* t = a.project().track(row.track)) t->automation.removeAll(row.param);
                    auto& cl = a.project().clips;
                    cl.erase(std::remove_if(cl.begin(), cl.end(), [&](const Clip& c) {
                                 return c.type == ClipType::Automation && c.track == row.track && c.paramId == row.param;
                             }), cl.end());
                }
                a.notifyChanged(false);
                a.commit(QStringLiteral("Remove automation"));
            }
            return;
        }
        bool group = false, folded = false, audio = false;
        { auto g = a.project().lock(); if (const Track* t = a.project().track(row.track)) { group = t->group; folded = t->folded; audio = t->kind == TrackKind::Audio; } }
        if (group && pt.x() < scrollX + 28) { foldGroup(row.track, !folded); return; }
        if (audio && a.engine().recordArmed() && toggleRect(row, -1, scrollX).adjusted(-4, -4, 1, 4).contains(pt)) {
            if (!a.engine().recordOn(row.track, !a.engine().isRecordedOn(row.track))) emit a.statusMessage(QStringLiteral("Stop the recording first."));
            update();
            return;
        }
        const bool solo = toggleRect(row, 1, scrollX).adjusted(-1, -4, 4, 4).contains(pt);
        if (solo || toggleRect(row, 0, scrollX).adjusted(-4, -4, 1, 4).contains(pt)) {
            if (solo) { toggleSolo(row.track, e->modifiers() & Qt::ControlModifier); return; }
            halfstar::toggleMute(row.track);
            return;
        }
        if (e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) { a.pickTrack(row.track, e->modifiers() & Qt::ControlModifier, e->modifiers() & Qt::ShiftModifier); return; }
        m_reorder.press(row.track, pt.y());
        return;
    }

    auto g = a.project().lock();
    Project& pr = a.project();
    bool nearRight = false, nearLeft = false;
    int id = clipAt(pt, &nearRight, &nearLeft);
    const auto tool = m_tool;
    if (e->button() != Qt::LeftButton) return;

    if (tool == Tool::Eraser) {
        if (id < 0) return;
        if (const Clip* c = pr.clip(id); c && c->points.size() > 1)
            if (const int point = pointAt(*c, pt); point >= 0) {
                g.unlock();
                editPoint(id, point, QStringLiteral("Delete automation point"), [](std::vector<AutoPoint>& p, size_t i) { p.erase(p.begin() + long(i)); });
                return;
            }
        pr.removeClip(id);
        g.unlock();
        a.notifyChanged(true);
        a.commit(QStringLiteral("Delete clip"));
        return;
    }
    if (tool == Tool::Scissors) {
        if (id >= 0) {
            clips::split(pr, id, snap(tickAt(pt.x())));
            g.unlock();
            a.notifyChanged(true);
            a.commit(QStringLiteral("Split clip"));
        }
        return;
    }

    // Empty space: the Select tool, or Ctrl / Shift with the pencil, draws a selection box
    const bool more = e->modifiers() & Qt::ShiftModifier;
    if (id < 0 && (tool == Tool::Select || rowIdx < 0 || (e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)))) {
        g.unlock();
        m_drag = Drag::Band;
        m_bandStart = more ? a.selectedClips() : std::set<int> {};
        m_bandPos = pt;
        a.selectClips(m_bandStart);
        update();
        return;
    }
    const Clip* under = id >= 0 ? pr.clip(id) : nullptr;
    const bool onPoint = under && (under->type == ClipType::Automation ? pointAt(*under, pt) : warpPointAt(*under, pt)) >= 0;
    if (id >= 0 && more && !onPoint && !(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
        // Shift+click: adds a clip to the selection, or takes it out
        g.unlock();
        std::set<int> ids = a.selectedClips();
        if (!ids.erase(id)) ids.insert(id);
        a.selectClips(ids, id);
        return;
    }

    if (id < 0) {
        const Row row = m_rows[size_t(rowIdx)];
        const Track* tr = pr.track(row.track);
        if (!tr) return;
        g.unlock();
        a.selectTrack(row.track);
        g.lock();
        if (!row.param.isEmpty()) {
            // New automation clip
            ParamRef ref = resolveParam(pr, row.param);
            if (!ref.valid()) return;
            Clip c;
            c.id = pr.newId();
            c.type = ClipType::Automation;
            c.track = row.track;
            c.paramId = row.param;
            c.start = std::max(0, int(std::floor(tickAt(pt.x()) / barTicks())) * barTicks());
            c.length = 4 * barTicks();
            c.points = { { 0, ref.norm() }, { c.length, ref.norm() } };
            pr.clips.push_back(c);
            id = c.id;
        } else if (tr->isInstrument()) {
            // New empty note clip (one bar)
            const int start = std::max(0, int(std::floor(tickAt(pt.x()) / barTicks())) * barTicks());
            id = pr.addNoteClip(row.track, start, barTicks()).id;
        } else {
            return;
        }
        m_changed = true;
    }
    Clip* c = pr.clip(id);
    if (!c) return;
    // A clip of the selection takes the others along
    std::set<int> picked = !m_changed && a.selectedClips().count(id) ? a.selectedClips() : std::set<int> { id };
    // Alt on an edge stretches; Ctrl and Alt together move what is inside. The clip is the only one to change
    const auto mods = e->modifiers() & (Qt::ControlModifier | Qt::AltModifier);
    const bool slips = mods == (Qt::ControlModifier | Qt::AltModifier) && c->type != ClipType::Automation;
    if (!m_changed && !onPoint && !onLine(*c, pt) && ((mods == Qt::AltModifier && (nearLeft || nearRight)) || slips)) {
        m_origs.clear();
        m_origNotes.clear();
        for (const int k : picked) {
            if (!slips) pr.makeUnique(k);
            const Clip* one = pr.clip(k);
            if (!one) continue;
            m_origs.push_back(*one);
            const Pattern* notes = one->type == ClipType::Notes ? pr.pattern(one->patternId) : nullptr;
            m_origNotes.push_back(notes ? *notes : Pattern {});
        }
        c = pr.clip(id);
        m_dragClip = id;
        m_orig = *c;
        m_drag = slips ? Drag::Slip : nearRight ? Drag::StretchEnd : Drag::StretchStart;
        const int track = c->track;
        g.unlock();
        a.selectTrack(track);
        a.selectClips(picked, id);
        update();
        return;
    }
    // Ctrl/Alt + drag: drag linked copies
    if (!m_changed && warpPointAt(*c, pt) < 0 && !onLine(*c, pt) && (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
        const bool linked = !(e->modifiers() & Qt::ShiftModifier);
        const int track = c->track, start = c->start, pattern = c->patternId;
        picked = clips::duplicate(pr, picked, 0, linked);
        m_copying = true;
        for (const int copy : picked) if (const Clip* k = pr.clip(copy); k && k->track == track && k->start == start && (!linked || k->patternId == pattern)) id = copy;
        if (!picked.count(id)) id = *picked.begin();
        c = pr.clip(id);
        m_changed = true;
        nearLeft = nearRight = false;
    }
    m_origs.clear();
    for (const int k : picked) if (const Clip* other = pr.clip(k)) m_origs.push_back(*other);
    m_dragClip = id;
    m_orig = *c;

    // Automation: click in the body to add / move a point
    const QRectF r = clipRect(*c);
    const bool line = !m_changed && onLine(*c, pt);
    const int grabbed = c->type == ClipType::Automation || line ? pointAt(*c, pt) : -1;
    if (line || (c->type == ClipType::Automation && pt.y() > r.top() + 16 && (grabbed >= 0 || !nearRight))) {
        const QRectF in = ClipPainter::automationArea(r);
        int best = grabbed;
        if (best < 0) {
            if (const int bend = bendAt(*c, pt); bend >= 0) {
                m_dragPoint = bend;
                m_drag = Drag::AutoBend;
                g.unlock();
                a.selectClip(id);
                update();
                return;
            }
            AutoPoint ap;
            ap.tick = std::clamp(magnet(tickAt(pt.x())) - c->start + c->offset, c->offset, c->length + c->offset);
            ap.value = float(std::clamp((in.bottom() - pt.y()) / in.height(), 0.0, 1.0));
            auto it = std::upper_bound(c->points.begin(), c->points.end(), ap.tick, [](int t, const AutoPoint& p) { return t < p.tick; });
            best = int(it - c->points.begin());
            c->points.insert(it, ap);
            m_changed = true;
        }
        m_dragPoint = best;
        m_drag = Drag::AutoPoint;
        g.unlock();
        a.selectClip(id);
        update();
        return;
    }
    m_drag = nearRight ? Drag::Resize : nearLeft ? Drag::Trim : Drag::Move;
    if (c->type == ClipType::Audio && !m_changed) if (const int f = fadeHandleAt(*c, pt)) m_drag = f == 1 ? Drag::FadeIn : Drag::FadeOut;
    if (const int w = m_changed ? -1 : warpPointAt(*c, pt); w >= 0) { m_drag = Drag::Warp; m_dragPoint = w; }
    const int track = c->track;
    g.unlock();
    a.selectTrack(track);
    a.selectClips(picked, id);
    update();
}

Qt::Orientations ArrangementView::dragScrolls() const {
    switch (m_drag) {
    case Drag::Move: case Drag::Band: return Qt::Horizontal | Qt::Vertical;
    case Drag::None: return m_reorder.track() ? Qt::Orientations(Qt::Vertical) : Qt::Orientations();
    case Drag::AutoBend: return {};
    default: return Qt::Horizontal;
    }
}

// The small buttons of a track: clicked twice quickly, they do not open its instrument
bool ArrangementView::onToggle(const Row& row, const QPointF& pt) const {
    for (int k = -1; k <= 1; ++k) if (toggleRect(row, k, scrollX).adjusted(-4, -4, 4, 4).contains(pt)) return true;
    return pt.x() < scrollX + 28;
}

QString ArrangementView::canvasHint(const QPointF& pt, QRectF* part) const {
    if (m_drag != Drag::None || m_reorder.track()) return {};
    if (pt.x() < scrollX + HEADER_W) {
        const int i = pt.y() < scrollY + headH() ? -1 : rowAt(pt.y());
        if (i < 0) return {};
        const Row& row = m_rows[size_t(i)];
        if (!row.param.isEmpty()) {
            if (pt.x() <= scrollX + HEADER_W - 24) return {};
            *part = QRectF(scrollX + HEADER_W - 24, row.y, 22, row.h);
            return QStringLiteral("Remove this automation");
        }
        if (App::get().engine().recordArmed()) {
            auto g = App::get().project().lock();
            const Track* t = App::get().project().track(row.track);
            if (const QRectF r = toggleRect(row, -1, scrollX); t && t->kind == TrackKind::Audio && r.adjusted(-1, -4, 1, 4).contains(pt)) {
                *part = r;
                return QStringLiteral("Record\nRecords on this track too. Right-click the track to choose its microphone, or what the studio plays");
            }
        }
        for (int k = 0; k < 2; ++k)
            if (const QRectF r = toggleRect(row, k, scrollX); r.adjusted(-1, -4, 1, 4).contains(pt)) {
                *part = r;
                return k == 0 ? QStringLiteral("Mute\nSilences this track") : QStringLiteral("Solo\nOnly the tracks in solo are heard. Ctrl+click: this one alone");
            }
        return {};
    }
    if (pt.y() >= scrollY + headH()) {
        auto g = App::get().project().lock();
        const Clip* c = App::get().project().clip(clipAt(pt));
        if (!c || c->type != ClipType::Automation) return {};
        const bool point = pointAt(*c, pt) >= 0;
        if (!point && bendAt(*c, pt) < 0) return {};
        *part = QRectF(pt.x() - 5, pt.y() - 5, 10, 10);
        return point ? QStringLiteral("Automation point\nDrag to move it (Shift: only up and down). Right-click: exact value, shape, delete")
                     : QStringLiteral("Bend\nDrag up or down to curve the way between the two points");
    }
    const double x = pt.x() - 1;
    if (inLyrics(pt)) {
        *part = QRectF(x, scrollY + RULER_H, 2, LYRICS_H);
        return QStringLiteral("Lyrics\nClick a line to play from there, drag it to move it (Alt: off the grid). Double-click to write");
    }
    if (pt.y() < scrollY + SECTION_H) { *part = QRectF(x, scrollY, 2, SECTION_H); return QStringLiteral("Parts of the song\nClick a part to loop it, or an empty place to name one: Intro, Verse, Drop…"); }
    if (pt.y() > scrollY + RULER_H - 11) { *part = QRectF(x, scrollY + RULER_H - 11, 2, 11); return QStringLiteral("Loop section\nDrag here to choose the bars that repeat"); }
    *part = QRectF(x, scrollY + SECTION_H, 2, RULER_H - SECTION_H - 11);
    return QStringLiteral("Playhead\nClick to play from here. Right-click: change the tempo from this bar");
}

std::optional<cursors::Kind> ArrangementView::cursorAt(const QPointF& pt, Qt::KeyboardModifiers modifiers) const {
    using cursors::Kind;
    if (m_reorder.active()) return Kind::Grabbing;
    switch (m_drag) {
    case Drag::Move: return m_copying ? Kind::Copy : Kind::Grabbing;
    case Drag::Resize: case Drag::Trim: case Drag::Words: return Kind::SizeH;
    case Drag::FadeIn: case Drag::FadeOut: return Kind::Fade;
    case Drag::Band: return Kind::Band;
    case Drag::Seek: return Kind::Seek;
    case Drag::Loop: return Kind::Loop;
    case Drag::AutoPoint: case Drag::Warp: return Kind::Point;
    case Drag::AutoBend: return Kind::Bend;
    case Drag::StretchEnd: case Drag::StretchStart: return Kind::Stretch;
    case Drag::Slip: return Kind::Slip;
    case Drag::None: break;
    }
    const bool shift = modifiers & Qt::ShiftModifier;
    if (pt.x() < scrollX + HEADER_W) {
        if (m_hoverAdd) return Kind::Pointer;
        const int row = pt.y() < scrollY + headH() ? -1 : rowAt(pt.y());
        if (row < 0) return Kind::Arrow;
        const Row& r = m_rows[size_t(row)];
        if (!r.param.isEmpty()) return pt.x() > scrollX + HEADER_W - 24 ? Kind::Pointer : Kind::Arrow;
        for (const int button : { -1, 0, 1 }) if (toggleRect(r, button, scrollX).adjusted(-1, -4, 1, 4).contains(pt)) return Kind::Pointer;
        return Kind::Grab;
    }
    if (pt.y() < scrollY + SECTION_H) return Kind::Pointer;
    if (pt.y() < scrollY + RULER_H) return shift || pt.y() > scrollY + RULER_H - 11 ? Kind::Loop : Kind::Seek;
    if (pt.y() < scrollY + headH()) return Kind::Pointer;
    auto g = App::get().project().lock();
    bool right = false, left = false;
    const int id = clipAt(pt, &right, &left);
    const Clip* c = id >= 0 ? App::get().project().clip(id) : nullptr;
    if (m_tool == Tool::Eraser) return Kind::Eraser;
    if (m_tool == Tool::Scissors) return Kind::Scissors;
    const auto mods = modifiers & (Qt::ControlModifier | Qt::AltModifier);
    if (!c) return m_tool == Tool::Pencil && !shift && !(mods & Qt::ControlModifier) && rowAt(pt.y()) >= 0 ? Kind::Pencil : Kind::Band;
    if (c->type == ClipType::Automation || onLine(*c, pt)) {
        if (pointAt(*c, pt) >= 0) return Kind::Point;
        if (bendAt(*c, pt) >= 0) return Kind::Bend;
        if (onLine(*c, pt) || (!right && pt.y() > clipRect(*c).top() + 16)) return Kind::Pencil;     // a click there adds a point
    }
    if (c->type == ClipType::Audio) {
        if (warpPointAt(*c, pt) >= 0) return Kind::Point;
        if (fadeHandleAt(*c, pt)) return Kind::Fade;
    }
    if (mods == (Qt::ControlModifier | Qt::AltModifier) && c->type != ClipType::Automation) return Kind::Slip;
    if (right || left) return mods == Qt::AltModifier ? Kind::Stretch : mods ? Kind::Copy : Kind::SizeH;
    return mods ? Kind::Copy : Kind::Grab;
}

void ArrangementView::canvasMove(QMouseEvent* e) {
    auto& a = App::get();
    const QPointF pt = e->position();
    if (m_reorder.track()) {
        m_reorder.move(pt.y(), trackPlaces());
        update();
        return;
    }
    if (m_drag == Drag::None) {
        const bool overAdd = pt.x() < scrollX + HEADER_W && pt.y() >= rowsBottom() && pt.y() < rowsBottom() + ADD_H;
        if (overAdd != m_hoverAdd) { m_hoverAdd = overAdd; update(); }
        if (overAdd) return;
        auto g = a.project().lock();
        const int id = clipAt(pt);
        if (id != m_hoverClip) { m_hoverClip = id; update(); }
        return;
    }
    if (m_drag == Drag::Seek) {
        a.engine().setPosition(std::max(0, snap(tickAt(pt.x()))));
        update();
        return;
    }
    if (m_drag == Drag::Band) {
        m_bandPos = pt;
        const QRectF box = QRectF(m_pressPos, m_bandPos).normalized();
        std::set<int> ids = m_bandStart;
        { auto g = a.project().lock(); for (const auto& c : a.project().clips) if (const QRectF r = clipRect(c); r.isValid() && r.intersects(box)) ids.insert(c.id); }
        a.selectClips(ids);
        update();
        return;
    }
    if (m_drag == Drag::Words) { moveLyrics(e); return; }
    if (m_drag == Drag::Loop) {
        const int bar = std::max(0, int(std::floor(tickAt(pt.x()) / barTicks())) * barTicks());
        {
            auto g = a.project().lock();
            a.project().loopStart = std::min(m_loopAnchor, bar);
            a.project().loopEnd = std::max(m_loopAnchor, bar) + barTicks();
        }
        m_changed = true;
        emit a.projectChanged();
        return;
    }
    auto g = a.project().lock();
    Clip* c = a.project().clip(m_dragClip);
    if (!c) return;
    const int dt = int(tickAt(pt.x()) - tickAt(m_pressPos.x()));
    if (m_drag == Drag::Move) {
        // All the picked clips move together, onto other tracks of the same kind too
        const int by = std::max(0, snap(m_orig.start + dt + snapTicks() / 2)) - m_orig.start;
        const int row = rowAt(pt.y());
        const int rows = row >= 0 ? a.project().trackIndex(m_rows[size_t(row)].track) - a.project().trackIndex(m_orig.track) : 0;
        const bool still = std::abs(dt) * pxPerTick < 4;
        if (still && !rows && !m_changed) return;       // a click, not a move
        clips::move(a.project(), m_origs, still ? 0 : by, rows);
    } else if (m_drag == Drag::Resize) {
        const int by = snap(m_orig.start + m_orig.length + dt + snapTicks() / 2) - m_orig.start - m_orig.length;
        for (const Clip& o : m_origs) if (Clip* k = a.project().clip(o.id)) k->length = std::max(std::min(o.length, snapTicks()), o.length + by);
    } else if (m_drag == Drag::StretchEnd || m_drag == Drag::StretchStart) {
        const bool right = m_drag == Drag::StretchStart;
        if (std::abs(dt) * pxPerTick < 3 && !m_changed) return;
        const int edge = snap((right ? m_orig.start : m_orig.start + m_orig.length) + dt + snapTicks() / 2);
        const int wanted = std::max(std::min(m_orig.length, TICKS_PER_STEP), right ? m_orig.start + m_orig.length - edge : edge - m_orig.start);
        // All of them by as much
        double by = 1;
        for (size_t i = 0; i < m_origs.size(); ++i) {
            const double k = clips::stretch(a.project(), m_origs[i], m_origs[i].type == ClipType::Notes ? &m_origNotes[i] : nullptr, int(std::lround(double(m_origs[i].length) * wanted / m_orig.length)), right);
            if (m_origs[i].id == m_dragClip) by = k;
        }
        g.unlock();
        emit a.statusMessage(QStringLiteral("%1 % of its length: %2").arg(int(std::lround(by * 100))).arg(by > 1.001 ? QStringLiteral("slower") : by < 0.999 ? QStringLiteral("faster") : QStringLiteral("as it was")));
        m_changed = true;
        update();
        return;
    } else if (m_drag == Drag::Slip) {
        if (std::abs(dt) * pxPerTick < 3 && !m_changed) return;
        // Notes stay on the grid; a sound is placed by ear
        for (const Clip& o : m_origs) clips::slip(a.project(), o, o.type == ClipType::Notes ? int(std::lround(double(dt) / TICKS_PER_STEP)) * TICKS_PER_STEP : dt, o.type == ClipType::Audio ? sourceLengthTicks(o) : 0);
    } else if (m_drag == Drag::Trim) {
        // The left edge moves, what is heard stays where it is
        const int by = snap(m_orig.start + dt + snapTicks() / 2) - m_orig.start;
        for (const Clip& o : m_origs) {
            Clip* k = a.project().clip(o.id);
            if (!k) continue;
            int d = std::clamp(by, -o.start, std::max(0, o.length - TICKS_PER_STEP));
            const Pattern* pat = o.type == ClipType::Notes ? a.project().pattern(o.patternId) : nullptr;
            const int period = pat ? std::max(TICKS_PER_STEP, pat->length) : 0;
            if (!period) d = std::max(d, -o.offset);     // nothing before the beginning of a sound
            k->start = o.start + d;
            k->length = o.length - d;
            k->offset = period ? ((o.offset + d) % period + period) % period : o.offset + d;
        }
    } else if (m_drag == Drag::FadeIn || m_drag == Drag::FadeOut) {
        const int at = std::clamp(int(tickAt(pt.x())) - c->start, 0, c->length);
        if (m_drag == Drag::FadeIn) c->fadeIn = std::max(0, std::min(at, c->length - c->fadeOut));
        else c->fadeOut = std::max(0, std::min(c->length - at, c->length - c->fadeIn));
    } else if (m_drag == Drag::Warp && m_dragPoint >= 0) {
        // On the grid, except with Alt
        const double at = tickAt(pt.x());
        warp::move(*c, size_t(m_dragPoint), (e->modifiers() & Qt::AltModifier ? int(std::lround(at)) : snap(at + snapTicks() / 2.0)) - c->start + c->offset);
    } else if (m_drag == Drag::AutoPoint && m_dragPoint >= 0 && m_dragPoint < int(c->points.size())) {
        const QRectF r = clipRect(*c);
        auto& ap = c->points[size_t(m_dragPoint)];
        const int lo = m_dragPoint > 0 ? c->points[size_t(m_dragPoint - 1)].tick : 0;
        const int hi = m_dragPoint + 1 < int(c->points.size()) ? c->points[size_t(m_dragPoint + 1)].tick : c->length + c->offset;
        // Shift: only up and down
        if (!(e->modifiers() & Qt::ShiftModifier)) ap.tick = std::clamp(magnet(tickAt(pt.x())) - c->start + c->offset, lo, std::max(lo, hi));
        const QRectF in = ClipPainter::automationArea(r);
        ap.value = float(std::clamp((in.bottom() - pt.y()) / in.height(), 0.0, 1.0));
    } else if (m_drag == Drag::AutoBend && m_dragPoint >= 0 && m_dragPoint + 1 < int(c->points.size())) {
        AutoPoint& from = c->points[size_t(m_dragPoint)];
        const AutoPoint& to = c->points[size_t(m_dragPoint + 1)];
        const QRectF in = ClipPainter::automationArea(clipRect(*c));
        const float value = float((in.bottom() - pt.y()) / in.height());
        if (std::abs(to.value - from.value) > 1e-3f) from.curve = automation::curveThrough((value - from.value) / (to.value - from.value));
        if (std::abs(from.curve) < 0.03f) from.curve = 0.f;     // straight is easy to find again
    }
    m_changed = true;
    update();
}

void ArrangementView::canvasRelease(QMouseEvent*) {
    auto& a = App::get();
    if (m_reorder.track()) {
        // A click on one of several: only this one stays picked
        if (const int track = m_reorder.track(); !m_reorder.release(trackPlaces())) a.pickTrack(track);
        update();
        return;
    }
    if (m_drag == Drag::Band) update();
    if (m_changed) {
        a.notifyChanged(m_drag != Drag::AutoPoint && m_drag != Drag::AutoBend && m_drag != Drag::Loop && m_drag != Drag::Words);
        a.commit(m_drag == Drag::Loop ? QStringLiteral("Loop section") : m_drag == Drag::Words ? QStringLiteral("Move a line") : m_drag == Drag::StretchEnd || m_drag == Drag::StretchStart ? QStringLiteral("Stretch") : m_drag == Drag::Slip ? QStringLiteral("Move inside the clip") : QStringLiteral("Arrangement"));
    }
    // A click on one clip of several, without moving them: only this one stays selected
    else if (m_drag == Drag::Move && m_origs.size() > 1) a.selectClip(m_dragClip);
    m_drag = Drag::None;
    m_changed = false;
    m_dragPoint = -1;
}

void ArrangementView::canvasDoubleClick(QMouseEvent* e) {
    auto& a = App::get();
    const QPointF pt = e->position();
    if (pt.y() < scrollY + SECTION_H) return;
    if (inLyrics(pt)) { emit a.lyricsRequested(); return; }
    if (pt.y() < scrollY + RULER_H) {
        // Double-click the ruler: toggle looping
        { auto g = a.project().lock(); a.project().looping = !a.project().looping; }
        emit a.projectChanged();
        return;
    }
    if (pt.x() < scrollX + HEADER_W) {
        const int row = rowAt(pt.y());
        if (row >= 0 && m_rows[size_t(row)].param.isEmpty() && !onToggle(m_rows[size_t(row)], pt)) {
            bool instrument;
            { auto g = a.project().lock(); const Track* t = a.project().track(m_rows[size_t(row)].track); instrument = t && t->isInstrument(); }
            if (instrument) a.openInstrument(m_rows[size_t(row)].track);
        }
        return;
    }
    int id;
    ClipType type = ClipType::Audio;
    {
        auto g = a.project().lock();
        id = clipAt(pt);
        if (Clip* c = a.project().clip(id)) type = c->type;
    }
    if (id >= 0 && type == ClipType::Notes) { a.openPianoRoll(id, int(tickAt(pt.x()))); return; }
    if (id < 0 || type != ClipType::Audio) return;
    {
        // The first of the two clicks may have made the point
        int point = -1;
        size_t points = 0;
        { auto g = a.project().lock(); if (const Clip* c = a.project().clip(id); c && !c->points.empty()) { point = pointAt(*c, pt); points = c->points.size(); } }
        if (point >= 0) {
            if (points > 1) editPoint(id, point, QStringLiteral("Delete a volume point"), [](std::vector<AutoPoint>& p, size_t i) { p.erase(p.begin() + long(i)); });
            return;
        }
    }
    // On a sound: holds this moment, to drag it; again on the handle: lets it go
    bool changed = false;
    {
        auto g = a.project().lock();
        Clip* c = a.project().clip(id);
        if (c && c->tempoSync && c->sourceBpm > 1) {
            const size_t count = c->warp.size();
            if (const int w = warpPointAt(*c, pt); w >= 0) warp::remove(*c, size_t(w));
            else warp::add(*c, int(std::lround(tickAt(pt.x()))) - c->start + c->offset);
            changed = c->warp.size() != count;
        }
    }
    if (!changed) { emit a.statusMessage(QStringLiteral("To move a part of this sound, turn on “Follow tempo” first.")); return; }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Stretch a part of a clip"));
}

void ArrangementView::addAutomationLane(int trackId, const QPoint& globalPos) {
    auto& a = App::get();
    QMenu m;
    {
        auto g = a.project().lock();
        const Track* t = a.project().track(trackId);
        if (!t) return;
        auto add = [&](QMenu* menu, const QString& id) {
            ParamRef r = resolveParam(a.project(), id);
            if (!r.valid()) return;
            QAction* act = menu->addAction(r.info.name);
            act->setEnabled(!t->automation.contains(id));
            QObject::connect(act, &QAction::triggered, [trackId, id] {
                auto& a = App::get();
                { auto g = a.project().lock(); if (Track* t = a.project().track(trackId)) t->automation << id; }
                emit a.projectChanged();
                a.commit(QStringLiteral("Add automation lane"));
            });
        };
        const QString base = QStringLiteral("tr/%1/").arg(trackId);
        add(&m, base + QStringLiteral("vol"));
        add(&m, base + QStringLiteral("pan"));
        add(&m, base + QStringLiteral("bend"));
        for (const Send& s : t->sends) add(&m, base + QStringLiteral("send/%1").arg(s.target));
        if (t->isInstrument()) {
            auto* inst = m.addMenu(QStringLiteral("Instrument"));
            for (size_t i = 0; i < instrumentParams(t->type).size(); ++i) add(inst, base + QStringLiteral("p/%1").arg(i));
            for (const auto& p : t->exposed) add(inst, base + QStringLiteral("v/%1").arg(p.id));
            inst->setEnabled(!inst->isEmpty());
        }
        for (const auto& s : t->noteEffects) {
            auto* menu = m.addMenu(notefx::nameOf(s));
            for (size_t i = 0; i < notefx::paramsOf(s.type).size(); ++i) add(menu, QStringLiteral("nf/%1/%2/%3").arg(trackId).arg(s.uid).arg(i));
            menu->setEnabled(!menu->isEmpty());
        }
        for (auto& e : t->effects) {
            if (e.type == EffectType::Vst3) {
                auto* fx = m.addMenu(e.pluginName);     // those that have a knob in the Mixer
                add(fx, QStringLiteral("fx/%1/%2/amount").arg(trackId).arg(e.uid));
                for (const auto& p : e.exposed) add(fx, QStringLiteral("fx/%1/%2/v/%3").arg(trackId).arg(e.uid).arg(p.id));
                continue;
            }
            auto* fx = m.addMenu(effectName(e.type));
            add(fx, QStringLiteral("fx/%1/%2/amount").arg(trackId).arg(e.uid));
            if (e.part >= EffectPart::Low) add(fx, QStringLiteral("fx/%1/%2/split").arg(trackId).arg(e.uid));
            for (size_t i = 0; i < effectParams(e.type).size(); ++i) add(fx, QStringLiteral("fx/%1/%2/%3").arg(trackId).arg(e.uid).arg(i));
        }
    }
    m.exec(globalPos);
}

void ArrangementView::canvasContextMenu(const QPoint& cpos, const QPoint& gpos) {
    auto& a = App::get();
    const QPointF pt = cpos;
    if (pt.y() < scrollY + SECTION_H) {
        if (pt.x() > scrollX + HEADER_W) sectionContextMenu(std::max(0, int(tickAt(pt.x()))), gpos);
        return;
    }
    if (inLyrics(pt)) { lyricsMenu(pt.x(), gpos); return; }
    if (pt.y() < scrollY + RULER_H) {
        QMenu m;
        bool looping;
        { auto g = a.project().lock(); looping = a.project().looping; }
        QAction* act = m.addAction(QStringLiteral("Loop playback"));
        act->setCheckable(true);
        act->setChecked(looping);
        connect(act, &QAction::toggled, this, [](bool on) {
            auto& a = App::get();
            { auto g = a.project().lock(); a.project().looping = on; }
            emit a.projectChanged();
        });
        m.addSeparator();
        fillTempoMenu(&m, std::max(0, int(tickAt(pt.x())) / barTicks() * barTicks()));
        m.exec(gpos);
        return;
    }
    const int rowIdx = rowAt(pt.y());
    if (pt.x() < scrollX + HEADER_W) {
        if (rowIdx < 0) {
            QMenu m;
            fillAddTrackMenu(&m);
            m.exec(gpos);
            return;
        }
        const int trackId = m_rows[size_t(rowIdx)].track;
        QMenu m;
        m.addAction(QStringLiteral("Add automation lane…"), this, [this, trackId, gpos] { addAutomationLane(trackId, gpos); });
        m.addAction(QStringLiteral("Track options…"), this, [trackId, gpos] { showTrackMenu(trackId, gpos); });
        m.exec(gpos);
        return;
    }
    int id;
    ClipType type = ClipType::Notes;
    int links = 1;
    {
        auto g = a.project().lock();
        id = clipAt(pt);
        if (Clip* c = a.project().clip(id)) { type = c->type; links = c->type == ClipType::Notes ? a.project().linkedCount(c->patternId) : 1; }
    }
    if (id < 0) {
        QMenu m;
        m.addAction(QStringLiteral("Paste at the playhead\tCtrl+V"), this, [this] { paste(); })->setEnabled(!m_clipboard.clips.empty());
        m.addAction(QStringLiteral("Select all\tCtrl+A"), this, [this] { selectAll(); });
        m.exec(gpos);
        return;
    }
    if (!a.selectedClips().count(id)) a.selectClip(id);
    QMenu m;
    if (type != ClipType::Notes) {
        int point = -1;
        { auto g = a.project().lock(); if (const Clip* c = a.project().clip(id)) point = c->points.empty() ? -1 : pointAt(*c, pt); }
        if (point >= 0) { fillPointMenu(&m, id, point); m.exec(gpos); return; }
    }
    if (type == ClipType::Notes) {
        m.addAction(Icons::get(Icons::Id::Piano), QStringLiteral("Open in piano roll"), this, [id] { App::get().openPianoRoll(id); });
        m.addSeparator();
        m.addAction(QStringLiteral("Duplicate (linked)\tCtrl+D"), this, [this] { duplicateSelected(true); });
        m.addAction(QStringLiteral("Duplicate (independent)\tCtrl+Shift+D"), this, [this] { duplicateSelected(false); });
        QAction* unique = m.addAction(QStringLiteral("Make unique"), this, [id] {
            auto& a = App::get();
            { auto g = a.project().lock(); a.project().makeUnique(id); }
            a.notifyChanged(false);
            a.commit(QStringLiteral("Make unique"));
        });
        unique->setEnabled(links > 1);
    } else {
        m.addAction(QStringLiteral("Duplicate\tCtrl+D"), this, [this] { duplicateSelected(false); });
        int takeCount = 1, now = 0;
        { auto g = a.project().lock(); if (const Clip* c = a.project().clip(id)) { takeCount = c->takes; now = c->take; } }
        if (type == ClipType::Audio && takeCount > 1) {
            auto* menu = m.addMenu(QStringLiteral("Take"));
            for (int i = 0; i < takeCount; ++i) {
                QAction* act = menu->addAction(QStringLiteral("Take %1").arg(i + 1), this, [this, i] {
                    editSelection(QStringLiteral("Take %1").arg(i + 1), [i](Project& p, const clips::Ids& ids) {
                        for (const int k : ids) if (Clip* c = p.clip(k); c && c->takes > 1) takes::choose(*c, i);
                        return ids;
                    });
                });
                act->setCheckable(true);
                act->setChecked(i == now);
            }
        }
    }
    m.addAction(QStringLiteral("Loop this clip"), this, [id] {
        auto& a = App::get();
        {
            auto g = a.project().lock();
            Clip* c = a.project().clip(id);
            if (!c) return;
            a.project().loopStart = c->start / barTicks() * barTicks();
            a.project().loopEnd = std::max(a.project().loopStart + barTicks(), meter().roundUp(c->start + c->length));
            a.project().looping = true;
        }
        a.engine().setPosition(a.project().loopStart);
        emit a.projectChanged();
        a.commit(QStringLiteral("Loop section"));
    });
    if (type != ClipType::Automation) m.addAction(QStringLiteral("Bounce to an audio track"), this, [id] { bounceClip(id); });
    if (type == ClipType::Notes) {
        int plugin = 0;
        { auto g = a.project().lock(); if (const Clip* c = a.project().clip(id)) if (const Track* t = a.project().track(c->track); t && t->isInstrument() && t->type == InstrumentType::Vst3) plugin = t->id; }
        if (plugin) m.addAction(QStringLiteral("Write the notes the plugin plays"), this, [plugin, id] { writePluginNotes(plugin, id); });
    }
    m.addAction(QStringLiteral("Mute / unmute\tShift+M"), this, [this] { toggleMute(); });
    m.addAction(QStringLiteral("Split at the playhead\tShift+S"), this, [this] { splitAtPlayhead(); });
    if (type != ClipType::Automation) m.addAction(QStringLiteral("Join the selected clips\tShift+J"), this, [] { ClipController::join(); })->setEnabled(App::get().selectedClips().size() > 1);
    if (type == ClipType::Audio) {
        m.addAction(QStringLiteral("Crossfade the selected clips\tShift+X"), this, [] { ClipController::crossfade(); })->setEnabled(App::get().selectedClips().size() > 1);
        m.addAction(QStringLiteral("Remove the silences"), this, [] { ClipController::removeSilences(); });
    }
    m.addSeparator();
    m.addAction(QStringLiteral("Cut\tCtrl+X"), this, [this] { copySelected(true); });
    m.addAction(QStringLiteral("Copy\tCtrl+C"), this, [this] { copySelected(false); });
    m.addAction(QStringLiteral("Paste at the playhead\tCtrl+V"), this, [this] { paste(); })->setEnabled(!m_clipboard.clips.empty());
    m.addSeparator();
    m.addAction(Icons::get(Icons::Id::Trash), QStringLiteral("Delete\tDel"), this, [this] { deleteSelected(); });
    m.addAction(QStringLiteral("Delete and close the gap\tCtrl+Del"), this, [this] { deleteAndClose(); });
    m.exec(gpos);
}

void ArrangementView::dropFiles(const QStringList& urls, qreal vx, qreal vy) {
    auto& a = App::get();
    const QPointF pt(vx + scrollX, vy + scrollY);
    const int rowIdx = rowAt(pt.y());
    int start = std::max(0, snap(tickAt(pt.x())));
    int targetTrack = 0;
    {
        auto g = a.project().lock();
        if (rowIdx >= 0) {
            const Track* t = a.project().track(m_rows[size_t(rowIdx)].track);
            if (t && t->kind == TrackKind::Audio && m_rows[size_t(rowIdx)].param.isEmpty()) targetTrack = t->id;
        }
    }
    int lastClip = 0;
    for (const QString& u : urls) {
        const QString path = u.startsWith(QStringLiteral("file:")) ? QUrl(u).toLocalFile() : u;
        if (!BrowserPanel::isAudio(path)) continue;
        QString err;
        SamplePtr s = SampleCache::instance().get(path, &err);
        if (!s) { emit a.statusMessage(err); continue; }
        double projectBpm;
        { auto g = a.project().lock(); projectBpm = a.project().tempoAt(start); }
        const double loopBpm = analysis::loopTempo(*s, projectBpm);
        auto g = a.project().lock();
        Project& pr = a.project();
        // Dropped outside an audio track: a new audio track named after the file
        const int track = targetTrack ? targetTrack : pr.addTrack(TrackKind::Audio, InstrumentType::Sampler, QFileInfo(path).completeBaseName().left(24)).id;
        Clip c;
        c.id = pr.newId();
        c.type = ClipType::Audio;
        c.track = track;
        c.start = start;
        c.audioPath = path;
        const double secs = s->seconds();
        c.sourceBpm = loopBpm > 0 ? loopBpm : projectBpm;
        c.tempoSync = loopBpm > 0 && secs > 1.0; // loops follow the tempo, one-shots and voices don't
        c.length = std::max(TICKS_PER_STEP, int(c.tempoSync ? secs * c.sourceBpm / 60.0 * PPQ : pr.tempoMap().after(start, secs) - start));
        if (c.tempoSync) c.length = std::max(barTicks(), int(std::round(double(c.length) / barTicks())) * barTicks());
        pr.clips.push_back(c);
        ++pr.structureVersion;
        lastClip = c.id;
        if (!targetTrack) start = c.start; // several files: one track each, same position
    }
    if (!lastClip) return;
    a.selectClip(lastClip);
    a.notifyChanged(true);
    a.commit(QStringLiteral("Add audio clip"));
}

void ArrangementView::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) { deleteSelected(); return; }
    if (e->modifiers() & Qt::ControlModifier) {
        switch (e->key()) {
        case Qt::Key_D: duplicateSelected(!(e->modifiers() & Qt::ShiftModifier)); return;
        case Qt::Key_A: selectAll(); return;
        case Qt::Key_C: copySelected(false); return;
        case Qt::Key_X: copySelected(true); return;
        case Qt::Key_V: paste(); return;
        case Qt::Key_Left: goToClip(-1, 0); return;
        case Qt::Key_Right: goToClip(1, 0); return;
        default: break;
        }
    } else if (e->modifiers() & Qt::AltModifier) {
        // the number row, also where digits need Shift (AZERTY)
        static const std::pair<int, int> tools[] = { { Qt::Key_1, Qt::Key_Ampersand }, { Qt::Key_2, Qt::Key_Eacute }, { Qt::Key_3, Qt::Key_QuoteDbl }, { Qt::Key_4, Qt::Key_Apostrophe } };
        for (int i = 0; i < 4; ++i) if (e->key() == tools[i].first || e->key() == tools[i].second) { setTool(i); return; }
    } else if ((e->modifiers() & Qt::ShiftModifier) && (e->key() == Qt::Key_M || e->key() == Qt::Key_S || e->key() == Qt::Key_J || e->key() == Qt::Key_X)) {
        // letters alone play notes
        switch (e->key()) {
        case Qt::Key_M: toggleMute(); break;
        case Qt::Key_S: splitAtPlayhead(); break;
        case Qt::Key_J: ClipController::join(); break;
        default: ClipController::crossfade(); break;
        }
        return;
    } else {
        switch (e->key()) {
        case Qt::Key_Left: nudge(-snapTicks()); return;
        case Qt::Key_Right: nudge(snapTicks()); return;
        case Qt::Key_Up: goToClip(0, -1); return;
        case Qt::Key_Down: goToClip(0, 1); return;
        case Qt::Key_Return: case Qt::Key_Enter: {
            auto& a = App::get();
            const int id = a.selectedClip();
            bool notes = false;
            { auto g = a.project().lock(); if (const Clip* c = a.project().clip(id)) notes = c->type == ClipType::Notes; }
            if (notes) a.openPianoRoll(id);
            return;
        }
        case Qt::Key_Escape: App::get().selectClip(0); return;
        default: break;
        }
    }
    CanvasItem::keyPressEvent(e);
}

} // namespace halfstar

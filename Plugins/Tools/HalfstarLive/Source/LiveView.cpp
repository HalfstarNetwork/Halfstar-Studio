// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "LiveView.h"
#include "core/App.h"
#include "core/MidiLinks.h"
#include "core/Section.h"
#include "quick/ArrangementStyle.h"
#include "quick/Studio.h"
#include "ui/widgets/Meter.h"

#include <QFileInfo>
#include <QMenu>
#include <QPainter>
#include <QSettings>
#include <algorithm>
#include <cmath>
#include <set>

namespace halfstar {

LiveView::LiveView(QQuickItem* parent) : CanvasItem(parent) {
    m_grid = std::clamp(QSettings().value("live/grid", 1).toInt(), 0, 4);
    auto& a = App::get();
    connect(&a, &App::projectChanged, this, &LiveView::rebuild);
    connect(&a, &App::notesChanged, this, [this] { update(); });
    connect(&a, &App::trackSelected, this, [this] { update(); });
    connect(&UiClock::instance(), &UiClock::tick, this, &LiveView::follow);
    rebuild();
}

QStringList LiveView::gridNames() const { return { QStringLiteral("At once"), QStringLiteral("Next bar"), QStringLiteral("2 bars"), QStringLiteral("4 bars"), QStringLiteral("Next beat") }; }
int LiveView::gridTicks(int grid) {
    const TimeSignature m = meter();
    return grid == 0 ? 0 : grid == 1 ? m.barTicks() : grid == 2 ? 2 * m.barTicks() : grid == 3 ? 4 * m.barTicks() : m.pulseTicks();
}
void LiveView::setGrid(int g) {
    if (g == m_grid) return;
    m_grid = std::clamp(g, 0, 4);
    QSettings().setValue("live/grid", m_grid);
    emit gridChanged();
}

void LiveView::rebuild() {
    {
        auto g = App::get().project().lock();
        const Project& p = App::get().project();
        m_scenes = live::scenes(p);
        m_tracks.clear();
        for (const Track& t : p.tracks)
            if (std::any_of(p.clips.begin(), p.clips.end(), [&](const Clip& c) { return c.track == t.id && c.type != ClipType::Automation; })) m_tracks.push_back(t.id);
        m_clips.clear();
        for (const auto& s : m_scenes) {
            auto& row = m_clips.emplace_back();
            for (const int t : m_tracks) row.push_back(live::clipIn(p, t, s));
        }
    }
    m_hover = { -1, -1 };
    contentChanged();
    emit contentsChanged();
}

void LiveView::follow() {
    auto& e = App::get().engine();
    const bool now = e.isLive();
    if (now != m_live) {
        m_live = now;
        m_state.clear();
        emit stateChanged();
        update();
    }
    if (!m_live || !isVisible()) return;
    m_state = e.launched();
    m_tick = e.positionTicks();
    update();
}

bool LiveView::canKeep() const { return m_live || !App::get().engine().heardLive().empty(); }

static void launchClip(int id, int grid) {
    auto& a = App::get();
    int track = 0;
    bool frozen = false;
    {
        auto g = a.project().lock();
        if (const Clip* c = a.project().clip(id)) track = c->track;
        if (const Track* t = track ? a.project().track(track) : nullptr) frozen = !t->frozen.isEmpty();
    }
    if (!track) return;
    if (frozen) { emit a.statusMessage(QStringLiteral("This track is frozen: unfreeze it to launch its clips.")); return; }
    const auto all = a.engine().launched();
    const auto it = all.find(track);
    const bool on = it != all.end() && (it->second.next >= 0 ? it->second.next == id : it->second.clip == id);
    a.engine().launch({ { track, on ? 0 : id } }, grid);
}

static void launchRow(const live::Scene& scene, int grid) {
    auto& a = App::get();
    std::vector<std::pair<int, int>> what;
    {
        auto g = a.project().lock();
        for (const Track& t : a.project().tracks) if (t.kind != TrackKind::Bus) what.push_back({ t.id, live::clipIn(a.project(), t.id, scene) });
    }
    a.engine().launch(what, grid);
}

static void silence(int grid) {
    auto& e = App::get().engine();
    std::vector<std::pair<int, int>> what;
    for (const auto& [track, l] : e.launched()) what.push_back({ track, 0 });
    if (e.isLive()) e.launch(what, grid);
}

void LiveView::launchParam(const QString& param) {
    const int grid = gridTicks(std::clamp(QSettings().value("live/grid", 1).toInt(), 0, 4)), n = param.section(QLatin1Char('/'), 2, 2).toInt();
    if (param.startsWith(QLatin1String("live/clip/"))) launchClip(n, grid);
    else if (param.startsWith(QLatin1String("live/stop/"))) silence(grid);
    else {
        std::vector<live::Scene> all;
        { auto g = App::get().project().lock(); all = live::scenes(App::get().project()); }
        for (const auto& s : all) if (s.start == n) { launchRow(s, grid); return; }
    }
}

void LiveView::launchScene(int row) {
    if (row < 0 || row >= rows()) return;
    launchRow(m_scenes[size_t(row)], gridTicks(m_grid));
    follow();
}

void LiveView::launchCell(int row, int column) {
    if (row < 0 || row >= rows() || column < 0 || column >= columns()) return;
    auto& a = App::get();
    const int track = m_tracks[size_t(column)], id = clip(row, column);
    a.selectTrack(track);
    if (id) launchClip(id, gridTicks(m_grid));
    else if (a.engine().isLive()) a.engine().launch({ { track, 0 } }, gridTicks(m_grid));
    follow();
}

void LiveView::stopAll() { silence(gridTicks(m_grid)); }

void LiveView::learn(const QString& param) {
    MidiLinks::instance().learn(param);
    emit App::get().statusMessage(QStringLiteral("Hit a pad or a key of your MIDI controller…"));
}

void LiveView::backToSong() { App::get().engine().leaveLive(); follow(); }

void LiveView::keep() {
    auto& a = App::get();
    if (a.engine().isLive()) a.engine().stop();
    const auto heard = a.engine().heardLive();
    int at;
    { auto g = a.project().lock(); at = live::write(a.project(), heard); }
    if (at < 0) { emit a.statusMessage(QStringLiteral("Launch some clips first.")); return; }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Keep a live take"));
    a.engine().setPosition(at);
    emit stateChanged();
    emit a.statusMessage(QStringLiteral("What you played is in the Arrangement, from bar %1.").arg(at / barTicks() + 1));
}

// ---------------------------------------------------------------------------
// Places
// ---------------------------------------------------------------------------
QSize LiveView::contentSize() const { return { int(SCENE_W + columns() * m_width) + GAP, int(HEAD_H + rows() * m_height) + GAP }; }
QRectF LiveView::cell(int row, int column) const { return QRectF(SCENE_W + column * m_width, HEAD_H + row * m_height, m_width - GAP, m_height - GAP).translated(GAP / 2.0, GAP / 2.0); }

QPoint LiveView::at(const QPointF& p) const {
    if (p.y() < scrollY + HEAD_H) return { -1, -1 };
    const int row = int((p.y() - HEAD_H) / m_height);
    if (row < 0 || row >= rows()) return { -1, -1 };
    if (p.x() < scrollX + SCENE_W) return { -1, row };
    const int column = int((p.x() - SCENE_W) / m_width);
    return column < columns() ? QPoint(column, row) : QPoint(-1, -1);
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
void LiveView::drawCell(QPainter& p, const QRectF& r, int row, int column) {
    const auto& t = Theme::c();
    const Project& pr = App::get().project();
    const auto style = ArrangementStyle::current();
    const int track = m_tracks[size_t(column)], id = clip(row, column);
    const Track* tr = pr.track(track);
    const auto found = std::find_if(pr.clips.begin(), pr.clips.end(), [id](const Clip& c) { return c.id == id; });
    const auto it = m_state.find(track);
    const AudioEngine::Launched state = m_live && it != m_state.end() ? it->second : AudioEngine::Launched {};
    const bool hover = m_hover == QPoint(column, row), blink = std::fmod(m_tick, PPQ) < PPQ / 2;
    if (!id || found == pr.clips.end() || !tr) {
        crisp::fill(p, r, hover && m_live ? t.hover : style.lane);
        if (!m_live) return;
        // Nothing here: it stops the track
        QColor c = t.textDim;
        c.setAlpha(state.next == 0 && blink ? 255 : 110);
        crisp::fill(p, QRectF(std::round(r.center().x()) - 4, std::round(r.center().y()) - 4, 8, 8), c);
        return;
    }
    const Clip& c = *found;
    const auto colors = style.clip(c.color.isValid() ? c.color : tr->color, false);
    const bool playing = state.clip == id, waiting = state.next == id, stopping = playing && state.next >= 0 && !waiting;
    // One turn of the pattern fills the cell
    const Pattern* pat = c.type == ClipType::Notes ? pr.pattern(c.patternId) : nullptr;
    const int turn = std::max(1, pat ? std::min(std::max(TICKS_PER_STEP, pat->length), std::max(c.length, TICKS_PER_STEP)) : c.length);
    Clip shown = c;
    shown.start = 0;
    shown.length = turn;
    const double scale = (r.width() - 1) / turn;
    ClipPainter painter(p, style, scale, [&](double tick) { return r.left() + tick * scale; });
    const QString name = !c.name.isEmpty() ? c.name : c.type == ClipType::Audio ? QFileInfo(c.audioPath).completeBaseName() : tr->name;
    painter.frame(r, colors, QStringLiteral("    ") + name, false, 0);
    if (pat) painter.notes(r, colors, shown, *pat, r);
    else if (const SamplePtr s = SampleCache::instance().get(c.audioPath)) {
        const double bpm = c.tempoSync && c.sourceBpm > 1 ? c.sourceBpm : pr.bpm;
        painter.audio(r, colors, shown, s->peaks, s->seconds() * bpm / 60 * PPQ, visibleRect());
    }
    if (hover) crisp::fill(p, r, QColor(255, 255, 255, 22));
    // A triangle, or a square while it plays
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    QColor ink = colors.bandInk;
    if ((waiting || stopping) && !blink) ink.setAlpha(70);
    p.setBrush(ink);
    const double x = r.left() + 5, y = r.top() + ClipPainter::BAND_H / 2;
    if (playing && !waiting) p.drawRect(QRectF(x, y - 3, 6, 6));
    else p.drawPolygon(QPolygonF({ QPointF(x, y - 4), QPointF(x + 7, y), QPointF(x, y + 4) }));
    p.setRenderHint(QPainter::Antialiasing, false);
    if (playing || waiting) {
        QColor edge = t.dark ? QColor(255, 255, 255) : QColor(0x16, 0x18, 0x1d);
        if (!playing && !blink) edge.setAlpha(60);
        p.setPen(QPen(edge, 2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(r.adjusted(1, 1, -1, -1));
    }
    if (playing) {
        const double offset = pat ? c.offset : 0, phase = std::fmod(std::max(0.0, m_tick - state.from) + offset, double(turn)) / turn;
        crisp::fill(p, QRectF(std::round(r.left() + phase * r.width()), r.top() + ClipPainter::BAND_H, 2, r.height() - ClipPainter::BAND_H - 2), t.dark ? QColor(255, 255, 255, 200) : QColor(0, 0, 0, 170));
    }
}

void LiveView::paintCanvas(QPainter& p, const QRect& vis) {
    const auto& t = Theme::c();
    auto& a = App::get();
    auto g = a.project().lock();
    const Project& pr = a.project();
    crisp::fill(p, vis, t.panel);
    for (int row = 0; row < rows(); ++row)
        for (int column = 0; column < columns(); ++column)
            if (const QRectF r = cell(row, column); r.intersects(vis)) drawCell(p, r, row, column);

    // Scenes, pinned to the left
    p.setRenderHint(QPainter::Antialiasing, false);
    crisp::fill(p, QRectF(scrollX, vis.top(), SCENE_W, vis.height()), t.panel);
    for (int row = 0; row < rows(); ++row) {
        const QRectF r(scrollX + 8, HEAD_H + row * m_height + GAP / 2.0, SCENE_W - 14, m_height - GAP);
        if (!r.intersects(vis)) continue;
        // On when all of its clips are
        bool on = m_live, any = false;
        for (int c = 0; c < columns(); ++c) {
            const auto it = m_state.find(m_tracks[size_t(c)]);
            const int now = it != m_state.end() ? it->second.clip : 0;
            on &= now == clip(row, c);
            any |= now != 0;
        }
        on &= any;
        const bool hover = m_hover == QPoint(-1, row);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(on ? t.accent : hover ? t.controlHover : t.control);
        p.drawRoundedRect(r, 6, 6);
        const QColor ink = on ? Theme::inkOn(t.accent) : t.text;
        p.setBrush(ink);
        const double x = r.left() + 12, y = r.center().y();
        p.drawPolygon(QPolygonF({ QPointF(x, y - 5), QPointF(x + 9, y), QPointF(x, y + 5) }));
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setPen(ink);
        p.setFont(Theme::uiFont(9.5, QFont::Medium));
        p.drawText(r.adjusted(30, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText(m_scenes[size_t(row)].name, Qt::ElideRight, int(r.width() - 36)));
    }
    // Tracks, pinned to the top
    crisp::fill(p, QRectF(vis.left(), scrollY, vis.width(), HEAD_H), t.panel);
    p.setFont(Theme::uiFont(9.5, QFont::DemiBold));
    for (int column = 0; column < columns(); ++column) {
        const Track* tr = pr.track(m_tracks[size_t(column)]);
        if (!tr) continue;
        const QRectF r(SCENE_W + column * m_width + GAP / 2.0, scrollY, m_width - GAP, HEAD_H);
        crisp::fill(p, QRectF(r.left(), r.bottom() - 6, r.width(), 3), tr->color);
        p.setPen(a.selectedTrack() == tr->id ? t.text : t.textDim);
        p.drawText(r.adjusted(2, 2, -2, -8), Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText(tr->name, Qt::ElideRight, int(r.width() - 4)));
    }
    crisp::fill(p, QRectF(scrollX, scrollY, SCENE_W, HEAD_H), t.panel);
}

// ---------------------------------------------------------------------------
// Mouse
// ---------------------------------------------------------------------------
void LiveView::canvasPress(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) return;
    const QPoint c = at(e->position());
    if (c.y() < 0) {
        const int column = int((e->position().x() - SCENE_W) / m_width);
        if (e->position().x() > scrollX + SCENE_W && column < columns()) App::get().selectTrack(m_tracks[size_t(column)]);
        return;
    }
    if (c.x() < 0) launchScene(c.y()); else launchCell(c.y(), c.x());
}

void LiveView::canvasMove(QMouseEvent* e) {
    const QPoint c = at(e->position());
    if (c == m_hover) return;
    m_hover = c;
    update();
}

QString LiveView::canvasHint(const QPointF& pos, QRectF* part) const {
    const QPoint c = at(pos);
    if (c.y() < 0) return {};
    if (c.x() < 0) {
        *part = QRectF(scrollX + 8, HEAD_H + c.y() * m_height, SCENE_W - 14, m_height);
        return QStringLiteral("Scene\nLaunches the whole row: this part of the song, over and over");
    }
    *part = cell(c.y(), c.x());
    if (!clip(c.y(), c.x())) return m_live ? QStringLiteral("Stop\nThis track falls silent") : QString();
    return QStringLiteral("Clip\nClick to launch it in time with the others, again to stop it. Right-click to change it");
}

void LiveView::canvasContextMenu(const QPoint& contentPos, const QPoint& globalPos) {
    const QPoint c = at(contentPos);
    if (c.y() < 0) return;
    auto& a = App::get();
    const int id = c.x() >= 0 ? clip(c.y(), c.x()) : 0;
    if (c.x() >= 0 && !id) return;
    const QString param = id ? live::clipParam(id) : live::sceneParam(m_scenes[size_t(c.y())].start);
    bool notes = false;
    QString pad;
    {
        auto g = a.project().lock();
        if (id) { const Clip* k = a.project().clip(id); if (!k) return; notes = k->type == ClipType::Notes; }
        pad = MidiLinks::describe(a.project(), param);
    }
    QMenu m;
    if (id) {
        m.addAction(notes ? QStringLiteral("Change its notes") : QStringLiteral("Show it in the Arrangement"), this, [this, id, c, notes] {
            auto& a = App::get();
            a.selectTrack(m_tracks[size_t(c.x())]);
            a.selectClip(id);
            if (notes) { auto g = a.project().lock(); if (const Clip* k = a.project().clip(id)) section::focus(a.project(), *k); }
            emit a.projectChanged();
            if (auto* s = Studio::instance()) emit s->panelRequested(notes ? QStringLiteral("pianoroll") : QStringLiteral("arrangement"));
        });
        m.addSeparator();
    }
    m.addAction(pad.isEmpty() ? QStringLiteral("Launch it with a MIDI pad…") : QStringLiteral("Launch it with another MIDI pad…"), this, [this, param] { learn(param); });
    if (!pad.isEmpty()) m.addAction(QStringLiteral("Forget %1").arg(pad), this, [param] { MidiLinks::instance().forget(param); });
    if (!id) m.addAction(QStringLiteral("Stop everything with a MIDI pad…"), this, [this] { learn(live::stopParam()); });
    m.exec(globalPos);
}

} // namespace halfstar

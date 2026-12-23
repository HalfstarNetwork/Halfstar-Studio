#include "WaveformItem.h"
#include "ui/Cursors.h"
#include "Hints.h"
#include "core/App.h"
#include "core/Sampling.h"
#include "ui/Theme.h"

#include <QCursor>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <algorithm>
#include <cmath>
#include <utility>

namespace halfstar {

static constexpr double kMargin = 6, kFlag = 13, kBar = 7;
static constexpr double kNear = 6;                 // pixels around a handle
static constexpr float kSmallest = 0.0005f;        // between two handles or slices

WaveformItem::WaveformItem(QQuickItem* parent) : CrispItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setAcceptHoverEvents(true);
    setAntialiasing(true);
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
    connect(&App::get(), &App::projectChanged, this, [this] { update(); });
}

void WaveformItem::setTrackId(int id) {
    if (id == m_track) return;
    m_track = id;
    showAll();
    emit trackIdChanged();
    update();
}

WaveformItem::State WaveformItem::state() const {
    State s;
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(m_track);
    if (!t || t->type != InstrumentType::Sampler || t->params.size() < size_t(SamplerP::Count)) return s;
    s.valid = true;
    s.path = t->samplePath;
    if (t->params[SamplerP::Slices] >= 0.5f) s.slices = t->slicePoints;
    s.start = t->params[SamplerP::Start];
    s.end = t->params[SamplerP::End];
    s.loop = int(t->params[SamplerP::Loop]);
    s.loopStart = t->params[SamplerP::LoopStart];
    s.crossfade = t->params[SamplerP::Crossfade];
    s.root = int(t->params[SamplerP::RootKey]);
    s.color = t->color;
    return s;
}

QRectF WaveformItem::area() const {
    return QRectF(kMargin, kFlag + 2, std::max(1.0, width() - 2 * kMargin), std::max(1.0, height() - kFlag - 2 - kBar - 6));
}
double WaveformItem::xOf(double place) const { const QRectF a = area(); return a.left() + (place - m_from) / (m_to - m_from) * a.width(); }
double WaveformItem::placeOf(double x) const { const QRectF a = area(); return m_from + (x - a.left()) / a.width() * (m_to - m_from); }

// ---------------------------------------------------------------------------
// View
// ---------------------------------------------------------------------------
void WaveformItem::setView(double from, double to) {
    const double size = std::clamp(to - from, 0.0005, 1.0);
    from = std::clamp(from, 0.0, 1.0 - size);
    if (from == m_from && from + size == m_to) return;
    m_from = from;
    m_to = from + size;
    emit viewChanged();
    update();
}
void WaveformItem::showAll() { setView(0, 1); }

void WaveformItem::zoom(double factor, double at) {
    const QRectF a = area();
    const double where = at < 0 ? 0.5 : std::clamp((at - a.left()) / a.width(), 0.0, 1.0);
    const double fixed = m_from + where * (m_to - m_from), size = std::clamp((m_to - m_from) / factor, 0.0005, 1.0);
    setView(fixed - where * size, fixed - where * size + size);
}

void WaveformItem::wheelEvent(QWheelEvent* e) {
    const QPoint d = e->angleDelta();
    if ((e->modifiers() & Qt::ShiftModifier) || std::abs(d.x()) > std::abs(d.y())) {
        const double by = -double(d.x() ? d.x() : d.y()) / 1200.0 * (m_to - m_from);
        setView(m_from + by, m_to + by);
    } else {
        zoom(std::pow(1.25, d.y() / 120.0), e->position().x());
    }
    e->accept();
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
void WaveformItem::paint(QPainter* pp) {
    QPainter& p = *pp;
    const auto& t = Theme::c();
    const State s = state();
    const SamplePtr sound = SampleCache::instance().get(s.path);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(t.border);
    p.setBrush(t.window);
    p.drawRoundedRect(QRectF(0.5, 0.5, width() - 1, height() - 1), 8, 8);
    if (!sound || sound->frames() < 2) {
        p.setPen(t.textDim);
        p.setFont(Theme::uiFont());
        p.drawText(QRectF(0, 0, width(), height()), Qt::AlignCenter, QStringLiteral("Drop a sound here, or click “Load sample”"));
        return;
    }
    const QColor color = s.color.isValid() ? s.color : t.accent;
    const QRectF a = area();
    const int frames = sound->frames();
    const bool slicing = s.slices.size() > 1;

    // The part that loops
    if (!slicing && s.loop) {
        QColor c = t.accent2;
        c.setAlpha(38);
        crisp::fill(p, QRectF(QPointF(std::max(a.left(), xOf(s.loopStart)), a.top()), QPointF(std::min(a.right(), xOf(s.end)), a.bottom())), c);
    }

    // The wave: from its peaks when it is seen from afar, from its samples when it is close
    const double mid = a.center().y(), half = a.height() * 0.48, perPixel = (m_to - m_from) * frames / a.width();
    const bool distant = (m_to - m_from) * double(sound->peaks.size()) >= a.width();
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(QPen(color, 1));
    if (perPixel >= 1.5) {
        for (int x = 0; x < int(a.width()); ++x) {
            const double f0 = m_from + (m_to - m_from) * x / a.width(), f1 = m_from + (m_to - m_from) * (x + 1) / a.width();
            float low = 0, high = 0;
            if (distant) {
                const int last = int(sound->peaks.size()) - 1;
                for (int i = std::min(last, int(f0 * (last + 1))); i <= std::min(last, int(f1 * (last + 1))); ++i) high = std::max(high, sound->peaks[size_t(i)]);
                low = -high;
            } else {
                low = 1; high = -1;
                for (int i = int(f0 * frames); i <= std::min(frames - 1, int(f1 * frames)); ++i) {
                    const float v = 0.5f * (sound->left[size_t(i)] + sound->right[size_t(i)]);
                    low = std::min(low, v);
                    high = std::max(high, v);
                }
            }
            p.drawLine(QPointF(a.left() + x, mid - std::min(1.f, high) * half), QPointF(a.left() + x, mid - std::max(-1.f, low) * half));
        }
    } else {
        p.setRenderHint(QPainter::Antialiasing);
        QPolygonF line;
        for (int i = std::max(0, int(m_from * frames) - 1); i <= std::min(frames - 1, int(m_to * frames) + 1); ++i)
            line << QPointF(std::clamp(xOf(double(i) / frames), a.left(), a.right()), mid - std::clamp(0.5 * (sound->left[size_t(i)] + sound->right[size_t(i)]), -1.0, 1.0) * half);
        p.drawPolyline(line);
    }

    auto shown = [&](double place) { return place >= m_from - 1e-9 && place <= m_to + 1e-9; };
    p.setFont(Theme::uiFont(7.5));
    // A line with its name on top; the name stays on the picture at both ends
    auto handle = [&](double place, const QString& name, const QColor& c, bool before) {
        if (!shown(place)) return;
        const double x = xOf(place), w = p.fontMetrics().horizontalAdvance(name) + 8;
        crisp::vline(p, x, 2, a.bottom(), c, 1);
        const QRectF flag(std::clamp(before ? x - w : x, 1.0, std::max(1.0, width() - w - 1)), 2, w, kFlag);
        crisp::fill(p, flag, c);
        p.setPen(Theme::inkOn(c));
        p.drawText(flag, Qt::AlignCenter, name);
    };
    if (slicing) {
        for (size_t i = 0; i < s.slices.size(); ++i) handle(s.slices[i], QString::number(i + 1), t.accent2, false);
    } else {
        // What is not played
        const QColor shade(t.dark ? QColor(0, 0, 0, 120) : QColor(255, 255, 255, 170));
        if (s.start > m_from) crisp::fill(p, QRectF(QPointF(a.left(), a.top()), QPointF(std::min(a.right(), xOf(s.start)), a.bottom())), shade);
        if (s.end < m_to) crisp::fill(p, QRectF(QPointF(std::max(a.left(), xOf(s.end)), a.top()), QPointF(a.right(), a.bottom())), shade);
        if (s.loop) {
            if (s.loop == 1) {
                // The crossfade: a slope that ends with the loop
                const double length = std::min({ double(s.crossfade) * sound->sampleRate / frames, double(s.loopStart), double(s.end - s.loopStart) });
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(QPen(t.accent2, 1));
                if (length > 0 && shown(s.end - length) && shown(s.end)) p.drawLine(QPointF(xOf(s.end - length), a.bottom()), QPointF(xOf(s.end), a.top()));
            }
            handle(s.loopStart, QStringLiteral("Loop"), t.accent2, false);
        }
        handle(s.end, QStringLiteral("End"), t.accent, true);
        handle(s.start, QStringLiteral("Start"), t.accent, false);
    }

    // Where we are in the sound, when only a part of it is shown
    if (zoomed()) {
        const QRectF bar(a.left(), height() - kBar - 3, a.width(), kBar);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(t.panelAlt);
        p.drawRoundedRect(bar, kBar / 2, kBar / 2);
        p.setBrush(t.textDim);
        p.drawRoundedRect(QRectF(bar.left() + m_from * bar.width(), bar.top(), std::max(12.0, (m_to - m_from) * bar.width()), kBar), kBar / 2, kBar / 2);
    }
}

// ---------------------------------------------------------------------------
// Mouse
// ---------------------------------------------------------------------------
WaveformItem::Hit WaveformItem::hitAt(const QPointF& pos, const State& s) const {
    if (!s.valid || s.path.isEmpty()) return {};
    if (zoomed() && pos.y() > height() - kBar - 6) return { Part::Bar };
    if (s.slices.size() > 1) {
        // the closest one; the first slice starts the sound and moves too
        int best = -1;
        double distance = kNear;
        for (size_t i = 0; i < s.slices.size(); ++i)
            if (const double d = std::abs(xOf(s.slices[i]) - pos.x()); d < distance) { distance = d; best = int(i); }
        // the number of a slice is a handle too
        if (best < 0 && pos.y() < kFlag + 2)
            for (size_t i = 0; i < s.slices.size(); ++i) if (const double x = xOf(s.slices[i]); pos.x() >= x && pos.x() < x + 14) best = int(i);
        return best >= 0 ? Hit { Part::Slice, best } : Hit { Part::Sound };
    }
    const double x = pos.x();
    const bool top = pos.y() < kFlag + 2;
    // At both ends the handles lie on the edge: their names give them more room
    const double names = 34;
    if (const double e = xOf(s.end); std::abs(x - e) < kNear || (top && x < e && x > e - names)) return { Part::End };
    if (s.loop) if (const double l = xOf(s.loopStart); (s.loopStart > s.start || !top) && (std::abs(x - l) < kNear || (top && x > l && x < l + names))) return { Part::LoopStart };
    if (const double b = xOf(s.start); std::abs(x - b) < kNear || (top && x > b && x < b + names)) return { Part::Start };
    return { Part::Sound };
}

void WaveformItem::play(int key, bool on) {
    App::get().engine().liveNote(m_track, key, on ? 0.85f : 0.f, on);
    m_playing = on ? key : -1;
}

void WaveformItem::mousePressEvent(QMouseEvent* e) {
    Hints::instance()->leave(this);
    const State s = state();
    if (!s.valid || s.path.isEmpty()) return;
    if (e->button() == Qt::RightButton) { sliceMenu(e->position(), s); return; }
    m_drag = hitAt(e->position(), s);
    m_moved = false;
    const double x = e->position().x();
    switch (m_drag.part) {
    case Part::Start: m_grab = xOf(s.start) - x; break;
    case Part::End: m_grab = xOf(s.end) - x; break;
    case Part::LoopStart: m_grab = xOf(s.loopStart) - x; break;
    case Part::Slice: m_grab = xOf(s.slices[size_t(m_drag.slice)]) - x; break;
    case Part::Bar: m_grab = x; break;
    case Part::Sound: {
        // Heard for as long as the button is held, like a key
        int index = 0;
        for (size_t i = 0; i < s.slices.size(); ++i) if (placeOf(x) >= s.slices[i]) index = int(i);
        play(s.root + index, true);
        break;
    }
    case Part::None: break;
    }
}

void WaveformItem::mouseMoveEvent(QMouseEvent* e) {
    const double x = e->position().x();
    if (m_drag.part == Part::None || m_drag.part == Part::Sound) return;
    if (m_drag.part == Part::Bar) {
        const double by = (x - m_grab) / area().width();
        m_grab = x;
        setView(m_from + by, m_to + by);
        return;
    }
    m_moved = true;
    place(std::clamp(placeOf(x + m_grab), 0.0, 1.0));
}

void WaveformItem::place(double at) {
    const float v = float(at);
    {
        auto g = App::get().project().lock();
        Track* t = App::get().project().track(m_track);
        if (!t || t->type != InstrumentType::Sampler) return;
        auto& p = t->params;
        switch (m_drag.part) {
        case Part::Start: p[SamplerP::Start] = std::clamp(v, 0.f, std::min(0.99f, p[SamplerP::End] - kSmallest)); break;
        case Part::End: p[SamplerP::End] = std::clamp(v, std::max(0.01f, std::max(p[SamplerP::Start], p[SamplerP::Loop] >= 0.5f ? p[SamplerP::LoopStart] : 0.f) + kSmallest), 1.f); break;
        case Part::LoopStart: p[SamplerP::LoopStart] = std::clamp(v, 0.f, std::min(0.99f, p[SamplerP::End] - kSmallest)); break;
        case Part::Slice: {
            auto& l = t->slicePoints;
            const size_t i = size_t(m_drag.slice);
            if (i >= l.size()) return;
            const float low = i ? l[i - 1] + kSmallest : 0.f, high = (i + 1 < l.size() ? l[i + 1] : 1.f) - kSmallest;
            if (high <= low) return;
            l[i] = std::clamp(v, low, high);
            p[SamplerP::Slices] = sampling::BY_HAND;
            break;
        }
        default: return;
        }
    }
    update();
}

void WaveformItem::mouseReleaseEvent(QMouseEvent*) {
    if (m_playing >= 0) play(m_playing, false);
    const Hit was = std::exchange(m_drag, Hit {});
    if (!m_moved) return;
    m_moved = false;
    if (was.part == Part::Slice) { App::get().commit(QStringLiteral("Move slice")); emit App::get().projectChanged(); }   // "By hand" in the list
    else App::get().commit(was.part == Part::Start ? QStringLiteral("Start of the sound") : was.part == Part::End ? QStringLiteral("End of the sound") : QStringLiteral("Start of the loop"));
}

void WaveformItem::editSlices(const QString& label, std::vector<float> slices) {
    std::sort(slices.begin(), slices.end());
    {
        auto g = App::get().project().lock();
        Track* t = App::get().project().track(m_track);
        if (!t || t->type != InstrumentType::Sampler) return;
        t->slicePoints = std::move(slices);
        t->params[SamplerP::Slices] = sampling::BY_HAND;
    }
    App::get().commit(label);
    emit App::get().projectChanged();
}

void WaveformItem::mouseDoubleClickEvent(QMouseEvent* e) {
    const State s = state();
    if (e->button() != Qt::LeftButton || !s.valid || s.path.isEmpty() || hitAt(e->position(), s).part != Part::Sound) return;
    if (s.slices.empty()) { showAll(); return; }
    std::vector<float> l = s.slices;
    l.push_back(float(std::clamp(placeOf(e->position().x()), 0.0, 1.0)));
    editSlices(QStringLiteral("Add slice"), l);
}

void WaveformItem::sliceMenu(const QPointF& pos, const State& s) {
    const Hit hit = hitAt(pos, s);
    const float at = float(std::clamp(placeOf(pos.x()), 0.0, 1.0));
    QMenu m;
    if (hit.part == Part::Slice && s.slices.size() > 2) {
        m.addAction(QStringLiteral("Delete slice %1").arg(hit.slice + 1), this, [this, s, hit] {
            std::vector<float> l = s.slices;
            l.erase(l.begin() + hit.slice);
            editSlices(QStringLiteral("Delete slice"), l);
        });
    }
    m.addAction(s.slices.empty() ? QStringLiteral("Cut in slices here") : QStringLiteral("Add a slice here"), this, [this, s, at] {
        std::vector<float> l = s.slices.empty() ? std::vector<float> { 0.f } : s.slices;
        l.push_back(std::max(at, kSmallest));
        editSlices(QStringLiteral("Add slice"), l);
    });
    m.addSeparator();
    m.addAction(QStringLiteral("Show the whole sound"), this, [this] { showAll(); })->setEnabled(zoomed());
    m.exec(QCursor::pos());
}

void WaveformItem::hoverMoveEvent(QHoverEvent* e) {
    const State s = state();
    const Hit h = hitAt(e->position(), s);
    setCursor(cursors::of(h.part == Part::None ? cursors::Kind::Arrow : h.part == Part::Sound || h.part == Part::Bar ? cursors::Kind::Pointer : cursors::Kind::SizeH));
    QString hint;
    switch (h.part) {
    case Part::Start: hint = QStringLiteral("Start\nThe sound begins here. Drag it"); break;
    case Part::End: hint = QStringLiteral("End\nThe sound stops or loops here. Drag it"); break;
    case Part::LoopStart: hint = QStringLiteral("Loop start\nThe sound comes back here for as long as the note is held. Drag it"); break;
    case Part::Slice: hint = QStringLiteral("Slice %1 : %2\nDrag it to move it, right-click to delete it").arg(h.slice + 1).arg(noteName(s.root + h.slice)); break;
    case Part::Sound: hint = s.slices.empty() ? QStringLiteral("Sound\nClick to hear it. Wheel: zoom. Shift+wheel: move. Right-click: cut in slices")
                                              : QStringLiteral("Slices\nClick one to hear it, double-click to add one. Wheel: zoom. Shift+wheel: move"); break;
    default: break;
    }
    const QRectF a = area();
    Hints::instance()->hover(this, hint, h.part == Part::Sound || h.part == Part::Bar ? a : QRectF(e->position().x() - kNear, a.top(), 2 * kNear, a.height()));
}
void WaveformItem::hoverLeaveEvent(QHoverEvent*) { Hints::instance()->leave(this); }

} // namespace halfstar

#include "ArrangementStyle.h"
#include "core/AudioCuts.h"
#include "core/Warp.h"
#include "core/Automation.h"
#include "CrispItem.h"

#include <QHash>
#include <QImage>
#include <QStaticText>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace halfstar {

static QColor mix(const QColor& a, const QColor& b, double amountOfB) {
    const double k = 1 - amountOfB;
    return QColor(int(a.red() * k + b.red() * amountOfB), int(a.green() * k + b.green() * amountOfB), int(a.blue() * k + b.blue() * amountOfB));
}

ArrangementStyle ArrangementStyle::current() {
    const auto& t = Theme::c();
    ArrangementStyle s;
    s.dark = t.dark;
    if (t.dark) {
        s.lane = t.field;
        s.laneShade = mix(t.field, Qt::white, 0.028);
        s.laneSelected = QColor(255, 255, 255, 9);
        s.lineGroup = mix(t.field, Qt::white, 0.17);
        s.lineBar = mix(t.field, Qt::white, 0.095);
        s.lineBeat = mix(t.field, Qt::white, 0.05);
        s.lineLane = mix(t.field, Qt::black, 0.42);
        s.outside = QColor(0, 0, 0, 34);
    } else {
        // the panel itself, a step darker: white would leave the clips floating on paper
        s.lane = mix(t.panel, QColor(0x5a, 0x62, 0x72), 0.13);
        s.laneShade = mix(t.panel, QColor(0x5a, 0x62, 0x72), 0.165);
        s.laneSelected = QColor(255, 255, 255, 70);
        s.lineGroup = mix(s.lane, Qt::black, 0.2);
        s.lineBar = mix(s.lane, Qt::black, 0.095);
        s.lineBeat = mix(s.lane, Qt::black, 0.045);
        s.lineLane = mix(s.lane, Qt::white, 0.55);
        s.outside = QColor(60, 66, 80, 16);
    }
    s.ruler = t.panel;
    s.rulerText = t.text;
    s.rulerDim = t.textDim;
    s.loopFill = QColor(t.accent.red(), t.accent.green(), t.accent.blue(), t.dark ? 40 : 28);
    s.loopEdge = t.accent;
    s.header = t.panel;
    s.headerSelected = t.dark ? mix(t.panel, Qt::white, 0.075) : mix(t.panel, Qt::black, 0.06);
    s.headerLine = t.border;
    return s;
}

ArrangementStyle::ClipColors ArrangementStyle::clip(const QColor& track, bool muted) const {
    QColor c = track;
    if (muted) c = mix(c, dark ? QColor(0x55, 0x57, 0x5e) : QColor(0xa9, 0xad, 0xb6), 0.8);
    ClipColors out;
    out.band = dark ? mix(c, Qt::black, 0.12) : c;
    out.bandInk = Theme::inkOn(out.band);
    out.body = dark ? mix(c, QColor(0x18, 0x19, 0x1c), 0.62) : mix(c, Qt::white, 0.5);
    out.content = dark ? mix(c, Qt::white, 0.5) : mix(c, QColor(0x10, 0x12, 0x18), 0.55);
    out.edge = dark ? mix(c, Qt::black, 0.7) : mix(c, Qt::black, 0.32);
    return out;
}

void ClipPainter::frame(const QRectF& r, const ArrangementStyle::ClipColors& c, const QString& title, bool selected, double titleLeft) {
    m_p.setRenderHint(QPainter::Antialiasing, false);
    crisp::fill(m_p, r, c.body);
    crisp::fill(m_p, QRectF(r.left(), r.top(), r.width(), BAND_H), c.band);
    m_p.setPen(selected ? (m_style.dark ? QColor(255, 255, 255) : QColor(0x16, 0x18, 0x1d)) : c.edge);
    m_p.setBrush(Qt::NoBrush);
    m_p.drawRect(r.adjusted(0, 0, -1, -1));
    if (selected && r.width() > 8) {
        m_p.setPen(QPen(m_style.dark ? QColor(255, 255, 255) : QColor(0x16, 0x18, 0x1d), 2));
        m_p.drawRect(r.adjusted(1, 1, -1, -1));
    }
    // the name stays readable when the start of a long clip is scrolled away
    const double left = std::max(r.left() + 5, titleLeft);
    const double room = r.right() - left - 4;
    if (room < 12) return;
    // The names of a song are few, and laying out a text takes longer than all the rest of a clip
    struct Name { QStaticText text; double y; };
    static thread_local QHash<std::pair<QString, int>, Name> names;
    static thread_local QFont font;
    if (const QFont now = Theme::uiFont(7.5, QFont::DemiBold); now != font || names.size() > 4000) { names.clear(); font = now; }
    const int width = int(room);
    static thread_local QHash<QString, int> widths;
    if (names.isEmpty()) widths.clear();
    auto full = widths.constFind(title);
    if (full == widths.constEnd()) full = widths.insert(title, QFontMetrics(font).horizontalAdvance(title) + 1);
    const std::pair key(title, std::min(width, *full));     // a clip with room to spare shows the same as the next one
    auto it = names.constFind(key);
    if (it == names.constEnd()) {
        const QFontMetrics metrics(font);
        Name name { QStaticText(metrics.elidedText(title, Qt::ElideRight, key.second)), (BAND_H - metrics.height()) / 2.0 };
        name.text.setTextFormat(Qt::PlainText);
        name.text.setPerformanceHint(QStaticText::AggressiveCaching);
        name.text.prepare({}, font);
        it = names.insert(key, name);
    }
    m_p.setFont(font);
    m_p.setPen(c.bandInk);
    m_p.drawStaticText(QPointF(left, r.top() + it->y), it->text);
}

void ClipPainter::notes(const QRectF& r, const ArrangementStyle::ClipColors& c, const Clip& clip, const Pattern& pattern, const QRectF& visible) {
    const QRectF in = inner(r);
    const int period = std::max(TICKS_PER_STEP, pattern.length);
    // where the pattern starts again
    m_p.setPen(c.edge);
    for (int rep = 1; rep * period - clip.offset < clip.length; ++rep) {
        const double x = std::floor(m_xOf(clip.start + rep * period - clip.offset));
        if (rep * period <= clip.offset) continue;
        crisp::line(m_p, QPointF(x, r.top() + BAND_H), QPointF(x, r.top() + BAND_H + 3));
        crisp::line(m_p, QPointF(x, r.bottom() - 5), QPointF(x, r.bottom() - 2));
    }
    if (pattern.notes.empty()) return;
    // While the song scrolls the notes stay the same: their picture is kept
    const double ratio = m_p.combinedTransform().m11();
    const QRectF area = r.adjusted(1, BAND_H, -1, -1);
    if (area.width() * ratio < 1500 && area.width() >= 1 && area.height() >= 1) {
        size_t key = qHashMulti(0, clip.length, clip.offset, period, m_px, area.width(), area.height(), ratio, c.content.rgba());
        for (const Note& n : pattern.notes) key = qHashMulti(key, n.start, n.length, n.key, n.mute);
        static thread_local QHash<size_t, QImage> kept;
        static thread_local qsizetype bytes = 0;
        auto it = kept.constFind(key);
        if (it == kept.constEnd()) {
            if (bytes > (48 << 20)) { kept.clear(); bytes = 0; }
            QImage image((area.size() * ratio).toSize().expandedTo({ 1, 1 }), QImage::Format_ARGB32_Premultiplied);
            image.setDevicePixelRatio(ratio);
            image.fill(Qt::transparent);
            QPainter p(&image);
            p.translate(-area.topLeft());
            ClipPainter alone(p, m_style, m_px, [&](double tick) { return r.left() + (tick - clip.start) * m_px; });
            alone.marks(r, c, clip, pattern, r);
            p.end();
            bytes += image.sizeInBytes();
            it = kept.insert(key, image);
        }
        m_p.drawImage(crisp::snapped(m_p, area).topLeft(), *it);
        return;
    }
    marks(r, c, clip, pattern, visible);
}

void ClipPainter::marks(const QRectF& r, const ArrangementStyle::ClipColors& c, const Clip& clip, const Pattern& pattern, const QRectF& visible) {
    const QRectF in = inner(r);
    const int period = std::max(TICKS_PER_STEP, pattern.length);
    int lo = 127, hi = 0;
    for (const Note& n : pattern.notes) { lo = std::min(lo, n.key); hi = std::max(hi, n.key); }
    const bool hits = lo == hi;                       // a drum row: one line of hits
    const double rows = std::max(8, hi - lo + 1);
    const double h = hits ? std::min(12.0, in.height() * 0.5) : std::clamp(in.height() / rows, 2.0, 4.0);
    const double pad = (rows - (hi - lo + 1)) / 2;    // small ranges sit in the middle
    const QRectF room = r.adjusted(1, BAND_H, -1, -1);
    std::vector<QRectF> marks;
    // Only what is in the window: a clip may last the whole song
    const double x0 = m_xOf(clip.start);
    const double from = (visible.left() - x0) / m_px, to = (visible.right() + 1 - x0) / m_px;
    const int first = std::max(0, int((from + clip.offset) / period) - 1);
    for (int rep = first; rep * period < std::min(double(clip.length), to) + clip.offset; ++rep)
        for (const Note& n : pattern.notes) {
            const int at = rep * period + n.start - clip.offset;
            if (n.mute || at < 0 || at >= clip.length || n.start >= period || at > to || at + n.length + 4 / m_px < from) continue;
            const double y = hits ? in.center().y() - h / 2 : in.top() + (hi - n.key + pad) / rows * (in.height() - h);
            const double w = hits ? std::clamp(n.length * m_px - 1, 2.0, 4.0) : std::max(2.0, n.length * m_px - 1);
            if (const QRectF mark = QRectF(x0 + at * m_px, y, w, h) & room; !mark.isEmpty()) marks.push_back(mark);
        }
    crisp::fill(m_p, marks, c.content);
}

void ClipPainter::audio(const QRectF& r, const ArrangementStyle::ClipColors& c, const Clip& clip, const std::vector<float>& peaks, double sourceTicks, const QRectF& visible) {
    const QRectF in = inner(r);
    if (peaks.empty() || sourceTicks <= 0) return;
    const double mid = in.center().y(), h = in.height() / 2;
    const double x0 = m_xOf(clip.start);
    static thread_local std::vector<QRectF> marks;
    marks.clear();
    // Where in the sound a tick of the clip is, 0..1
    const bool warped = clip.tempoSync && !clip.warp.empty();
    const double seconds = warped ? warp::secondsAt(clip, sourceTicks) : 1;
    const auto place = [&](double tick) { return warped ? warp::secondsAt(clip, tick) / seconds : tick / sourceTicks; };
    const int from = int(std::max(in.left(), visible.left())), to = int(std::min(in.right(), visible.right() + 1));
    for (int x = from; x < to; ++x) {
        const double tick = (x - x0) / m_px + clip.offset, next = tick + 1 / m_px;
        if (tick < 0 || tick >= sourceTicks) continue;
        // the loudest peak under this pixel: zoomed out, no transient disappears
        const size_t a = std::min(size_t(place(tick) * double(peaks.size())), peaks.size() - 1);
        const size_t b = std::clamp(size_t(place(next) * double(peaks.size())), a + 1, std::max(peaks.size(), a + 1));
        float v = 0;
        for (size_t i = a; i < b && i < peaks.size(); ++i) v = std::max(v, peaks[i]);
        const double y = std::min(h, v * h * clip.gain * (clip.points.empty() ? 1.f : cuts::lineGain(automation::valueAt(clip.points, tick))));
        marks.emplace_back(x, mid - y, 1, 2 * y);
    }
    crisp::fill(m_p, marks, c.content);
}

void ClipPainter::warpPoints(const QRectF& r, const ArrangementStyle::ClipColors& c, const Clip& clip, bool handles) {
    if (!clip.tempoSync) return;
    QColor line = c.content;
    line.setAlpha(handles ? 150 : 60);
    m_p.save();
    for (const WarpPoint& w : clip.warp) {
        const double x = std::round(m_xOf(clip.start + w.tick - clip.offset));
        if (x < r.left() || x > r.right()) continue;
        crisp::fill(m_p, QRectF(x, r.top() + BAND_H, 1, r.height() - BAND_H - 1), line);
        if (!handles) continue;
        m_p.setRenderHint(QPainter::Antialiasing);
        m_p.setPen(Qt::NoPen);
        m_p.setBrush(c.content);
        m_p.drawPolygon(QPolygonF({ QPointF(x - 4, r.bottom() - 1), QPointF(x + 5, r.bottom() - 1), QPointF(x + 0.5, r.bottom() - 8) }));
        m_p.setRenderHint(QPainter::Antialiasing, false);
    }
    m_p.restore();
}

void ClipPainter::fades(const QRectF& r, const ArrangementStyle::ClipColors& c, const Clip& clip, bool handles) {
    const double top = r.top() + BAND_H, bottom = r.bottom() - 1;
    const double in = std::min(clip.fadeIn * m_px, r.width()), out = std::min(clip.fadeOut * m_px, r.width());
    m_p.save();
    m_p.setRenderHint(QPainter::Antialiasing);
    auto shade = [&](double edge, double inner) {      // what the fade takes away
        if (std::abs(inner - edge) < 1) return;
        QPainterPath path(QPointF(edge, bottom));
        for (int i = 1; i <= 16; ++i) path.lineTo(edge + (inner - edge) * i / 16.0, bottom - std::sin(i / 16.0 * M_PI / 2) * (bottom - top));
        const QPainterPath curve = path;
        path.lineTo(edge, top);
        path.closeSubpath();
        m_p.fillPath(path, QColor(0, 0, 0, m_style.dark ? 105 : 60));
        m_p.setPen(QPen(c.content, 1.2));
        m_p.setBrush(Qt::NoBrush);
        m_p.drawPath(curve);
    };
    shade(r.left(), r.left() + in);
    shade(r.right(), r.right() - out);
    if (handles) {
        m_p.setPen(QPen(c.edge, 1));
        m_p.setBrush(c.content);
        for (const double x : { r.left() + std::max(in, 4.0), r.right() - std::max(out, 4.0) }) m_p.drawEllipse(QPointF(x, top + 4), 3.5, 3.5);
    }
    m_p.restore();
}

void ClipPainter::automation(const QRectF& r, const ArrangementStyle::ClipColors& c, const Clip& clip, bool handles, bool volume) {
    const QRectF in = automationArea(r);
    if (clip.points.empty()) return;
    const auto at = [&](double tick, float value) { return QPointF(m_xOf(clip.start + tick - clip.offset), in.bottom() - value * in.height()); };
    const auto place = [&](const AutoPoint& a) { return at(a.tick, a.value); };
    QPainterPath line(place(clip.points.front()));
    for (size_t i = 1; i < clip.points.size(); ++i) {
        const AutoPoint& a = clip.points[i - 1];
        const AutoPoint& b = clip.points[i];
        if (a.hold) line.lineTo(at(b.tick, a.value));
        else if (a.curve != 0.f && a.value != b.value) {
            const int steps = std::clamp(int((b.tick - a.tick) * m_px / 3), 4, 64);
            for (int k = 1; k < steps; ++k) {
                const float t = float(k) / float(steps);
                line.lineTo(at(a.tick + double(b.tick - a.tick) * t, a.value + (b.value - a.value) * automation::bend(t, a.curve)));
            }
        }
        line.lineTo(place(b));
    }
    // the first and the last values last until the edges of the clip
    const double left = std::min(r.left(), line.elementAt(0).x), right = std::max(r.right(), place(clip.points.back()).x());
    const QPainterPath edge = line;
    QPainterPath area(QPointF(left, r.bottom()));
    area.lineTo(left, line.elementAt(0).y);
    area.connectPath(line);
    area.lineTo(right, place(clip.points.back()).y());
    area.lineTo(right, r.bottom());
    area.closeSubpath();
    m_p.save();
    m_p.setClipRect(r.adjusted(1, BAND_H, -1, -1), Qt::IntersectClip);
    m_p.setRenderHint(QPainter::Antialiasing);
    QColor fill = c.content;
    fill.setAlpha(50);
    if (volume) {       // it stands out from the waveform, on a light body or a dark one
        line = QPainterPath();
        line.moveTo(left, area.elementAt(1).y);
        line.connectPath(edge);
        line.lineTo(right, place(clip.points.back()).y());
        m_p.setBrush(Qt::NoBrush);
        m_p.setPen(QPen(c.body, 3.5));
        m_p.drawPath(line);
    } else m_p.fillPath(area, fill);
    m_p.setBrush(Qt::NoBrush);
    m_p.setPen(QPen(c.content, 1.5));
    m_p.drawPath(line);
    if (handles) {
        m_p.setBrush(c.body);
        m_p.setPen(QPen(c.content, 1.2));
        for (size_t i = 0; i + 1 < clip.points.size(); ++i) if (QPointF h; bendHandle(r, clip, i, &h)) m_p.drawEllipse(h, 2.8, 2.8);
    }
    m_p.setPen(QPen(c.edge, 1));
    m_p.setBrush(c.content);
    if (!volume || handles) for (const auto& a : clip.points) m_p.drawEllipse(place(a), 3.2, 3.2);
    m_p.restore();
}

bool ClipPainter::bendHandle(const QRectF& r, const Clip& clip, size_t segment, QPointF* place) const {
    const AutoPoint& a = clip.points[segment];
    const AutoPoint& b = clip.points[segment + 1];
    if (a.hold || std::abs(a.value - b.value) < 0.02f || (b.tick - a.tick) * m_px < 26) return false;
    const QRectF in = automationArea(r);
    const double value = a.value + (b.value - a.value) * automation::bend(0.5f, a.curve);
    *place = QPointF(m_xOf(clip.start - clip.offset + (a.tick + b.tick) / 2.0), in.bottom() - value * in.height());
    return true;
}

} // namespace halfstar

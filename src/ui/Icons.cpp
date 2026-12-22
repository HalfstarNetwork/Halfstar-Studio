#include "Icons.h"
#include "AnalogIcons.h"
#include "PluginIcons.h"
#include "Theme.h"

#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <cmath>

namespace halfstar::Icons {

namespace {

// Draws the icon in a 16x16 logical square
void draw(QPainter& p, Id id, const QColor& c, double width = 1.5) {
    p.setRenderHint(QPainter::Antialiasing);
    QPen pen(c, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    auto fill = [&] { p.setPen(Qt::NoPen); p.setBrush(c); };
    switch (id) {
    case Id::Play: {
        fill();
        QPainterPath path;
        path.moveTo(4.5, 3); path.lineTo(13, 8); path.lineTo(4.5, 13); path.closeSubpath();
        p.drawPath(path);
        break;
    }
    case Id::Stop: fill(); p.drawRoundedRect(QRectF(4, 4, 8, 8), 1, 1); break;
    case Id::Record: fill(); p.drawEllipse(QPointF(8, 8), 4.5, 4.5); break;
    case Id::Metronome: {
        QPainterPath path;
        path.moveTo(4, 14); path.lineTo(6.5, 2); path.lineTo(9.5, 2); path.lineTo(12, 14); path.closeSubpath();
        p.drawPath(path);
        p.drawLine(QPointF(4.8, 10.5), QPointF(11.2, 10.5));
        p.drawLine(QPointF(8, 10.5), QPointF(10.5, 4.5));
        break;
    }
    case Id::Pencil:
        p.drawLine(QPointF(3, 13), QPointF(4, 10));
        p.drawLine(QPointF(4, 10), QPointF(11, 3));
        p.drawLine(QPointF(11, 3), QPointF(13, 5));
        p.drawLine(QPointF(13, 5), QPointF(6, 12));
        p.drawLine(QPointF(6, 12), QPointF(3, 13));
        break;
    case Id::Scissors:
        p.drawEllipse(QPointF(4.5, 11.5), 2, 2);
        p.drawEllipse(QPointF(11.5, 11.5), 2, 2);
        p.drawLine(QPointF(6, 10), QPointF(12, 2.5));
        p.drawLine(QPointF(10, 10), QPointF(4, 2.5));
        break;
    case Id::Eraser: {
        QPainterPath path;
        path.moveTo(2.5, 10); path.lineTo(9, 3.5); path.lineTo(13.5, 8); path.lineTo(8.5, 13); path.lineTo(5.5, 13); path.closeSubpath();
        p.drawPath(path);
        p.drawLine(QPointF(5.5, 7), QPointF(10, 11.5));
        p.drawLine(QPointF(8.5, 13), QPointF(13.5, 13));
        break;
    }
    case Id::Headphones: {
        QPainterPath path;
        path.moveTo(3, 10.5); path.lineTo(3, 8);
        path.arcTo(QRectF(3, 3, 10, 10), 180, -180);
        path.lineTo(13, 10.5);
        p.drawPath(path);
        fill();
        p.drawRoundedRect(QRectF(2.2, 9, 3, 4.6), 1, 1);
        p.drawRoundedRect(QRectF(10.8, 9, 3, 4.6), 1, 1);
        break;
    }
    case Id::Takes:     // the best part of each one
        for (int i = 0; i < 3; ++i) {
            const double y = 3.5 + 4.5 * i, x = 2 + 4 * i;
            if (i > 0) p.drawLine(QPointF(2, y), QPointF(x - 1.2, y));
            if (i < 2) p.drawLine(QPointF(x + 5.2, y), QPointF(14, y));
            p.drawRoundedRect(QRectF(x, y - 1.4, 4, 2.8), 0.8, 0.8);
        }
        break;
    case Id::Crossfade: {
        QPainterPath path;
        path.moveTo(2, 4); path.cubicTo(8, 4, 11, 7, 14, 12.5);
        path.moveTo(14, 4); path.cubicTo(8, 4, 5, 7, 2, 12.5);
        p.drawPath(path);
        break;
    }
    case Id::Mic: {
        p.drawRoundedRect(QRectF(6, 2, 4, 7), 2, 2);
        QPainterPath path;
        path.moveTo(3.8, 7.5);
        path.arcTo(QRectF(3.8, 3.3, 8.4, 8.4), 180, 180);
        p.drawPath(path);
        p.drawLine(QPointF(8, 11.8), QPointF(8, 14));
        p.drawLine(QPointF(5.8, 14), QPointF(10.2, 14));
        break;
    }
    case Id::Plus: p.drawLine(QPointF(8, 3), QPointF(8, 13)); p.drawLine(QPointF(3, 8), QPointF(13, 8)); break;
    case Id::Minus: p.drawLine(QPointF(3, 8), QPointF(13, 8)); break;
    case Id::Loop: {
        p.drawArc(QRectF(2.5, 4, 11, 8), 30 * 16, 300 * 16);
        fill();
        QPainterPath a;
        a.moveTo(11, 2.5); a.lineTo(14, 5); a.lineTo(10.5, 6.5); a.closeSubpath();
        p.drawPath(a);
        break;
    }
    case Id::ZoomIn:
    case Id::ZoomOut:
        p.drawEllipse(QPointF(7, 7), 4, 4);
        p.drawLine(QPointF(10, 10), QPointF(13.5, 13.5));
        p.drawLine(QPointF(5, 7), QPointF(9, 7));
        if (id == Id::ZoomIn) p.drawLine(QPointF(7, 5), QPointF(7, 9));
        break;
    case Id::Left: p.drawPolyline(QPolygonF({ { 10, 4 }, { 6, 8 }, { 10, 12 } })); break;
    case Id::Right: p.drawPolyline(QPolygonF({ { 6, 4 }, { 10, 8 }, { 6, 12 } })); break;
    case Id::WinMinimize: p.setPen(QPen(c, 1.0)); p.drawLine(QPointF(3.5, 8.5), QPointF(12.5, 8.5)); break;
    case Id::WinMaximize: p.setPen(QPen(c, 1.0)); p.drawRect(QRectF(3.5, 3.5, 9, 9)); break;
    case Id::WinRestore:
        p.setPen(QPen(c, 1.0));
        p.drawRect(QRectF(3.5, 5.5, 7, 7));
        p.drawPolyline(QPolygonF({ { 5.5, 5.5 }, { 5.5, 3.5 }, { 12.5, 3.5 }, { 12.5, 10.5 }, { 10.5, 10.5 } }));
        break;
    case Id::WinClose:
        p.setPen(QPen(c, 1.0));
        p.drawLine(QPointF(3.5, 3.5), QPointF(12.5, 12.5));
        p.drawLine(QPointF(12.5, 3.5), QPointF(3.5, 12.5));
        break;
    case Id::Link:
        p.drawRoundedRect(QRectF(2, 6, 7, 4.5), 2.2, 2.2);
        p.drawRoundedRect(QRectF(7, 5.5, 7, 4.5), 2.2, 2.2);
        break;
    case Id::Piano:
        p.drawRoundedRect(QRectF(2.5, 3, 11, 10), 1.5, 1.5);
        p.drawLine(QPointF(6.2, 8.5), QPointF(6.2, 13)); p.drawLine(QPointF(9.8, 8.5), QPointF(9.8, 13));
        fill();
        p.drawRect(QRectF(5.2, 3, 2, 5.5)); p.drawRect(QRectF(8.8, 3, 2, 5.5));
        break;
    case Id::Mixer:
        for (int k = 0; k < 3; ++k) {
            const qreal x = 4 + k * 4;
            p.drawLine(QPointF(x, 2.5), QPointF(x, 13.5));
        }
        fill();
        p.drawRoundedRect(QRectF(2.5, 9, 3, 2), 0.8, 0.8);
        p.drawRoundedRect(QRectF(6.5, 4.5, 3, 2), 0.8, 0.8);
        p.drawRoundedRect(QRectF(10.5, 7, 3, 2), 0.8, 0.8);
        break;
    case Id::Grid:
        if (width >= 1.5) fill();
        for (int y = 0; y < 3; ++y)
            for (int x = 0; x < 3; ++x) p.drawRoundedRect(QRectF(2.5 + x * 4, 2.5 + y * 4, 3, 3), 0.7, 0.7);
        break;
    case Id::Capture:
        // a note falling into a tray
        p.drawPolyline(QPolygonF({ { 2.5, 9.5 }, { 2.5, 13 }, { 13.5, 13 }, { 13.5, 9.5 } }));
        p.drawLine(QPointF(8, 2.5), QPointF(8, 9.5));
        p.drawPolyline(QPolygonF({ { 5, 6.8 }, { 8, 9.8 }, { 11, 6.8 } }));
        break;
    case Id::Up: p.drawPolyline(QPolygonF({ { 4, 10 }, { 8, 6 }, { 12, 10 } })); break;
    case Id::Down: p.drawPolyline(QPolygonF({ { 4, 6 }, { 8, 10 }, { 12, 6 } })); break;
    case Id::Trash:
        p.drawLine(QPointF(3, 4.5), QPointF(13, 4.5));
        p.drawLine(QPointF(6.5, 4.5), QPointF(7, 2.5)); p.drawLine(QPointF(7, 2.5), QPointF(9, 2.5)); p.drawLine(QPointF(9, 2.5), QPointF(9.5, 4.5));
        p.drawPolyline(QPolygonF({ { 4.5, 4.5 }, { 5.3, 13.5 }, { 10.7, 13.5 }, { 11.5, 4.5 } }));
        break;
    case Id::Copy:
        p.drawRoundedRect(QRectF(5.5, 5.5, 8, 8), 1.5, 1.5);
        p.drawPolyline(QPolygonF({ { 10.5, 3.5 }, { 10.5, 2.5 }, { 2.5, 2.5 }, { 2.5, 10.5 }, { 3.5, 10.5 } }));
        break;
    case Id::Folder: {
        QPainterPath path;
        path.moveTo(2, 4); path.lineTo(6.5, 4); path.lineTo(8, 5.5); path.lineTo(14, 5.5); path.lineTo(14, 13); path.lineTo(2, 13); path.closeSubpath();
        p.drawPath(path);
        break;
    }
    case Id::Plugin:
        p.drawRoundedRect(QRectF(3, 5, 10, 8), 1.5, 1.5);
        p.drawLine(QPointF(6, 5), QPointF(6, 2.5));
        p.drawLine(QPointF(10, 5), QPointF(10, 2.5));
        break;
    case Id::Pattern:
        for (int r = 0; r < 3; ++r) for (int k = 0; k < 3; ++k)
            if ((r + k) % 2 == 0) { fill(); p.drawRect(QRectF(3 + k * 3.7, 3 + r * 3.7, 2.6, 2.6)); }
            else { p.setPen(QPen(c, 1)); p.setBrush(Qt::NoBrush); p.drawRect(QRectF(3.3 + k * 3.7, 3.3 + r * 3.7, 2, 2)); }
        break;
    case Id::Song:
        fill();
        p.drawRoundedRect(QRectF(2, 3, 6, 3), 1, 1);
        p.drawRoundedRect(QRectF(9, 3, 5, 3), 1, 1);
        p.drawRoundedRect(QRectF(4, 7.5, 8, 3), 1, 1);
        p.drawRoundedRect(QRectF(2, 12, 4, 2), 1, 1);
        break;
    case Id::Mute: {
        fill();
        QPainterPath s;
        s.moveTo(2.5, 6); s.lineTo(5, 6); s.lineTo(8.5, 3); s.lineTo(8.5, 13); s.lineTo(5, 10); s.lineTo(2.5, 10); s.closeSubpath();
        p.drawPath(s);
        p.setPen(QPen(c, 1.5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(10.5, 6), QPointF(14, 10)); p.drawLine(QPointF(14, 6), QPointF(10.5, 10));
        break;
    }
    case Id::Solo: p.drawEllipse(QPointF(8, 8), 5, 5); fill(); p.drawEllipse(QPointF(8, 8), 2, 2); break;
    case Id::Gear: {
        p.drawEllipse(QPointF(8, 8), 2.2, 2.2);
        QPainterPath g;
        for (int i = 0; i < 8; ++i) {
            const qreal a0 = i * M_PI / 4 - 0.22, a1 = i * M_PI / 4 + 0.22;
            const qreal r1 = 5.2, r2 = 6.8;
            QPointF p0(8 + r1 * std::cos(a0), 8 + r1 * std::sin(a0));
            if (i == 0) g.moveTo(p0); else g.lineTo(p0);
            g.lineTo(8 + r2 * std::cos(a0), 8 + r2 * std::sin(a0));
            g.lineTo(8 + r2 * std::cos(a1), 8 + r2 * std::sin(a1));
            g.lineTo(8 + r1 * std::cos(a1), 8 + r1 * std::sin(a1));
        }
        g.closeSubpath();
        p.drawPath(g);
        break;
    }
    case Id::Search: p.drawEllipse(QPointF(7, 7), 4.2, 4.2); p.drawLine(QPointF(10.2, 10.2), QPointF(13.5, 13.5)); break;
    case Id::Home:
        p.drawPolyline(QPolygonF({ { 2.5, 8 }, { 8, 3 }, { 13.5, 8 } }));
        p.drawPolyline(QPolygonF({ { 4.5, 7 }, { 4.5, 13 }, { 11.5, 13 }, { 11.5, 7 } }));
        break;
    case Id::Star: {
        QPainterPath st;
        for (int i = 0; i < 10; ++i) {
            const qreal a = -M_PI / 2 + i * M_PI / 5, r = (i % 2) ? 2.6 : 6.2;
            QPointF pt(8 + r * std::cos(a), 8.5 + r * std::sin(a));
            if (i == 0) st.moveTo(pt); else st.lineTo(pt);
        }
        st.closeSubpath();
        fill();
        p.drawPath(st);
        break;
    }
    case Id::Dice:
        p.drawRoundedRect(QRectF(2.5, 2.5, 11, 11), 2.5, 2.5);
        fill();
        for (QPointF d : { QPointF(5.5, 5.5), QPointF(8, 8), QPointF(10.5, 10.5) }) p.drawEllipse(d, 1.1, 1.1);
        break;
    case Id::Chord:
        fill();
        for (int i = 0; i < 3; ++i) p.drawRoundedRect(QRectF(3 + i * 0.6, 11 - i * 4, 10, 2.6), 1, 1);
        break;
    case Id::Midi:
        p.drawEllipse(QPointF(8, 8), 6, 6);
        fill();
        for (int i = 0; i < 5; ++i) {
            const qreal a = M_PI + i * M_PI / 4;
            p.drawEllipse(QPointF(8 + 3.6 * std::cos(a), 8 + 3.6 * std::sin(a)), 0.9, 0.9);
        }
        break;
    case Id::Save:
        p.drawRoundedRect(QRectF(2.5, 2.5, 11, 11), 2, 2);
        p.drawRect(QRectF(5, 2.5, 6, 3.5));
        p.drawRect(QRectF(4.5, 8.5, 7, 5));
        break;
    case Id::Clock:
        p.drawEllipse(QPointF(8, 8), 5.8, 5.8);
        p.drawPolyline(QPolygonF({ { 8, 4.5 }, { 8, 8 }, { 10.5, 9.5 } }));
        break;
    case Id::Wave:
        p.drawPolyline(QPolygonF({ { 2, 8 }, { 4, 8 }, { 5.5, 3.5 }, { 7, 12.5 }, { 8.5, 5 }, { 10, 11 }, { 11.5, 8 }, { 14, 8 } }));
        break;
    case Id::Select: {
        QPainterPath s;
        s.moveTo(4, 2.5); s.lineTo(12.5, 9); s.lineTo(8.6, 9.6); s.lineTo(6.4, 13.2); s.closeSubpath();
        p.drawPath(s);
        break;
    }
    case Id::ZoomX: p.drawLine(QPointF(2, 8), QPointF(14, 8)); p.drawPolyline(QPolygonF({ { 4.5, 5.5 }, { 2, 8 }, { 4.5, 10.5 } })); p.drawPolyline(QPolygonF({ { 11.5, 5.5 }, { 14, 8 }, { 11.5, 10.5 } })); break;
    case Id::ZoomY: p.drawLine(QPointF(8, 2), QPointF(8, 14)); p.drawPolyline(QPolygonF({ { 5.5, 4.5 }, { 8, 2 }, { 10.5, 4.5 } })); p.drawPolyline(QPolygonF({ { 5.5, 11.5 }, { 8, 14 }, { 10.5, 11.5 } })); break;
    case Id::Fit: for (int i = 0; i < 4; ++i) { const double sx = i % 2 ? 1 : -1, sy = i / 2 ? 1 : -1; p.drawPolyline(QPolygonF({ { 8 + sx * 2.5, 8 + sy * 5 }, { 8 + sx * 5.5, 8 + sy * 5 }, { 8 + sx * 5.5, 8 + sy * 2 } })); } break;
    case Id::Follow: p.drawLine(QPointF(4, 2.5), QPointF(4, 13.5)); p.drawLine(QPointF(7, 8), QPointF(13, 8)); p.drawPolyline(QPolygonF({ { 10.5, 5.5 }, { 13, 8 }, { 10.5, 10.5 } })); break;
    case Id::Cloud: {
        QPainterPath s(QPointF(4.5, 12.5));
        s.cubicTo(1, 12.5, 1, 8, 4.2, 7.8); s.cubicTo(4.4, 3, 11, 2.8, 11.6, 7); s.cubicTo(15.2, 7, 15.2, 12.5, 11.8, 12.5); s.closeSubpath();
        p.drawPath(s);
        break;
    }
    case Id::Community: p.drawEllipse(QPointF(8, 8), 6, 6); p.drawEllipse(QPointF(8, 8), 2.6, 6); p.drawLine(QPointF(2, 8), QPointF(14, 8)); break;
    case Id::People:
        p.drawEllipse(QPointF(6, 5.2), 2.6, 2.6); p.drawArc(QRectF(1.5, 9, 9, 9), 0, 180 * 16);
        p.drawArc(QRectF(8.6, 2.8, 4.8, 4.8), -110 * 16, 230 * 16); p.drawArc(QRectF(7.5, 9, 7, 9), 0, 75 * 16); break;
    case Id::Person:
        p.drawEllipse(QPointF(8, 5.4), 2.8, 2.8); p.drawArc(QRectF(2.8, 9.4, 10.4, 10), 0, 180 * 16); break;
    default: drawPlugin(p, id, c); break;
    }
}

class Engine : public QIconEngine {
public:
    explicit Engine(Id id) : m_id(id) {}
    void paint(QPainter* p, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        const auto& t = Theme::c();
        QColor c = state == QIcon::On ? t.accent : t.text;
        if (mode == QIcon::Disabled) c = t.textDim;
        if (m_id == Id::Record && state == QIcon::Off) c = QColor("#e5484d");
        if (m_id == Id::Record && state == QIcon::On) c = QColor("#ff6369");
        if (Theme::look().analogIcons()) {
            if (m_id == Id::Mute && mode == QIcon::Active) c = t.accent;
            const int px = std::min(rect.width(), rect.height());
            p->drawImage(rect.x() + (rect.width() - px) / 2, rect.y() + (rect.height() - px) / 2, render(m_id, c, px));
            return;
        }
        p->save();
        const qreal s = std::min(rect.width(), rect.height()) / 16.0;
        p->translate(rect.x() + (rect.width() - 16 * s) / 2, rect.y() + (rect.height() - 16 * s) / 2);
        p->scale(s, s);
        draw(*p, m_id, c);
        p->restore();
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        return scaledPixmap(size, mode, state, 1.0);
    }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
        QPixmap pm(size * scale);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        paint(&p, QRect(QPoint(0, 0), pm.size()), mode, state);
        p.end();
        pm.setDevicePixelRatio(scale);
        return pm;
    }
    QIconEngine* clone() const override { return new Engine(m_id); }
private:
    Id m_id;
};

} // namespace

QIcon get(Id id) { return QIcon(new Engine(id)); }

static QImage flat(Id id, const QColor& color, int px, double width = 1.5) {
    QImage img(px, px, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.scale(px / 16.0, px / 16.0);
    draw(p, id, color, width);
    return img;
}

QImage render(Id id, const QColor& color, int px, bool fine) {
    if (fine) return flat(id, color, px, 1.05);
    if (!Theme::look().analogIcons()) return flat(id, color, px);
    // White is for what lies on a colour: a tile of the Browser, a main button
    QImage img(px, px, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    const bool onColour = color.rgb() == qRgb(255, 255, 255);
    if (!onColour) {
        // Lit from behind when it is on; further away when it does not matter now
        if (color.rgb() == Theme::c().accent.rgb()) {
            QRadialGradient glow(QPointF(px / 2.0, px / 2.0), px / 2.0);
            glow.setColorAt(0, QColor(color.red(), color.green(), color.blue(), 170));
            glow.setColorAt(1, QColor(color.red(), color.green(), color.blue(), 0));
            p.fillRect(img.rect(), glow);
        }
        if (color.rgb() == Theme::c().textDim.rgb()) p.setOpacity(0.72);
        p.save();
        p.scale(px / 16.0, px / 16.0);
        const bool there = drawObject(p, id, color);
        p.restore();
        if (there) return img;
        p.setOpacity(1);
    }
    p.end();
    return engrave(flat(id, color, px), color);
}

bool fromName(const QString& name, Id* id) {
    static const char* names[] = { "play", "stop", "record", "metronome", "pencil", "scissors", "eraser", "plus", "minus", "loop",
                                   "zoom-in", "zoom-out", "up", "down", "trash", "copy", "folder", "plugin", "pattern", "song", "mute",
                                   "solo", "wave", "gear", "search", "home", "star", "dice", "chord", "midi", "save", "clock",
                                   "left", "right", "win-minimize", "win-maximize", "win-restore", "win-close", "link", "piano",
                                   "mixer", "grid", "capture", "select", "zoom-x", "zoom-y", "fit", "follow", "cloud", "community", "people", "person",
                                   "eq", "filter", "tune", "stereo", "compress", "limit", "bands", "drive", "crush", "tape", "console",
                                   "reverb", "delay", "chorus", "gate", "pump", "speed", "halo", "deess", "transient", "phaser", "tremolo", "bass", "bell", "strings", "macro", "saw", "score", "lyrics",
                                   "headphones", "mic", "crossfade",
                                   "repeat", "vinyl",
                                   "amp", "vocoder", "clip", "ride", "drum", "echo", "shimmer", "double", "shift", "room", "rotor", "fork", "trim", "denoise", "dyn-eq", "par-eq", "smooth", "needle", "drawbars", "grains",
                                   "takes" };
    for (int i = 0; i < int(sizeof(names) / sizeof(names[0])); ++i)
        if (name == QLatin1String(names[i])) { *id = Id(i); return true; }
    return false;
}

} // namespace halfstar::Icons

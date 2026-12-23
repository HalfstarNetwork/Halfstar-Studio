#include "Cursors.h"

#include <QGuiApplication>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <algorithm>
#include <array>

namespace halfstar::cursors {

static constexpr int SIZE = 32;
static const QColor INK(0x16, 0x17, 0x1b), PAPER(0xff, 0xff, 0xff), PINK(0xff, 0x5c, 0x8a), GOLD(0xff, 0xc4, 0x4d), BLUE(0x4d, 0xa8, 0xff), GREEN(0x3d, 0xd6, 0x78);

QPoint hot(Kind k) {
    switch (k) {
    case Kind::Pointer: return { 13, 7 };
    case Kind::Pencil: return { 8, 24 };
    case Kind::Eraser: return { 10, 22 };
    case Kind::Scissors: return { 16, 7 };
    case Kind::Band: return { 13, 13 };
    case Kind::Seek: return { 12, 16 };
    default: return { 16, 16 };
    }
}

static const QPen EDGE(INK, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);     // one pixel is seen, around the shape

static void body(QPainter& p, const QPainterPath& shape, const QColor& fill = PAPER) {
    p.setPen(EDGE);
    p.setBrush(INK);
    p.drawPath(shape);
    p.fillPath(shape, fill);
}
// The same for a line
static void line(QPainter& p, const QPainterPath& way, qreal width = 1.5, const QColor& c = PAPER) {
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(INK, width + 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(way);
    p.setPen(QPen(c, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(way);
}
static QPainterPath poly(std::initializer_list<QPointF> points) {
    QPainterPath path;
    path.addPolygon(QPolygonF(QList<QPointF>(points)));
    path.closeSubpath();
    return path;
}
static QPainterPath round(qreal x, qreal y, qreal w, qreal h, qreal r) { QPainterPath path; path.addRoundedRect(x, y, w, h, r, r); return path; }
static void turn(QPainter& p, qreal degrees) { p.translate(16, 16); p.rotate(degrees); p.translate(-16, -16); }

// The heads of two arrows that leave the middle, and what joins them to it
static QPainterPath arrows(qreal reach, qreal head = 3.4, qreal from = 0) {
    QPainterPath path;
    for (const int side : { -1, 1 }) {
        path = path.united(poly({ { 16 + side * reach, 16 }, { 16 + side * (reach - head), 16 - head }, { 16 + side * (reach - head), 16 + head } }));
        if (from < reach - head) path = path.united(side > 0 ? round(16 + from, 15.25, reach - head - from + 0.5, 1.5, 0) : round(16 - reach + head - 0.5, 15.25, reach - head - from + 0.5, 1.5, 0));
    }
    return path;
}

// A hand. top: how far each finger goes
static void hand(QPainter& p, std::array<qreal, 4> top, bool thumb) {
    QPainterPath path = round(11.6, 15, 11.2, 9.6, 3.6);
    constexpr qreal WIDE = 2.8, LEFT = 11.6;
    for (size_t i = 0; i < 4; ++i) path = path.united(round(LEFT + qreal(i) * WIDE, top[i], WIDE, 19 - top[i], WIDE / 2));
    if (thumb) {
        QTransform t;
        t.translate(12.4, 21);
        t.rotate(-40);
        path = path.united(t.map(round(-1.4, -6.4, 2.8, 8, 1.4)));
    }
    body(p, path.simplified());
    p.setPen(QPen(INK, 0.7, Qt::SolidLine, Qt::RoundCap));
    for (size_t i = 1; i < 4; ++i) p.drawLine(QPointF(LEFT + qreal(i) * WIDE, std::max(top[i], top[i - 1]) + 1.6), QPointF(LEFT + qreal(i) * WIDE, 17));
}

static void draw(QPainter& p, Kind k) {
    switch (k) {
    case Kind::Pointer: hand(p, { 7, 12.6, 13.2, 14.2 }, true); break;
    case Kind::Grab: hand(p, { 9.6, 8, 8.6, 10.8 }, true); break;
    case Kind::Grabbing: hand(p, { 13, 12.4, 12.8, 13.8 }, false); break;
    case Kind::Copy: {
        hand(p, { 13, 12.4, 12.8, 13.8 }, false);
        QPainterPath plus(QPointF(25.5, 7));
        plus.lineTo(25.5, 13);
        plus.moveTo(22.5, 10);
        plus.lineTo(28.5, 10);
        line(p, plus, 1.6, GREEN);
        break;
    }
    case Kind::Move: {
        const QPainterPath across = arrows(9);
        QTransform t;
        t.translate(16, 16);
        t.rotate(90);
        t.translate(-16, -16);
        body(p, across.united(t.map(across)));
        break;
    }
    case Kind::SizeV:
        turn(p, 90);
        [[fallthrough]];
    case Kind::SizeH:
        body(p, arrows(9.5, 3.4, 2.6));
        body(p, round(15.25, 10.5, 1.5, 11, 0.7));
        break;
    case Kind::Stretch: {
        body(p, arrows(10.5, 3.4, 7.2));
        QPainterPath spring(QPointF(11, 16));
        for (int i = 0; i < 4; ++i) spring.lineTo(12.2 + i * 2.5, i % 2 ? 19.4 : 12.6);
        spring.lineTo(21, 16);
        line(p, spring, 1.3, GOLD);
        break;
    }
    case Kind::Slip: {
        for (const int side : { -1, 1 }) {
            QPainterPath edge(QPointF(16 + side * 8, 10));
            edge.lineTo(16 + side * 10, 10);
            edge.lineTo(16 + side * 10, 22);
            edge.lineTo(16 + side * 8, 22);
            line(p, edge, 1.4);
        }
        body(p, arrows(6.6, 2.8), GOLD);
        break;
    }
    case Kind::Pencil: {
        p.translate(8, 24);
        p.rotate(45);       // the tip is down here, the rest goes up
        body(p, poly({ { 0, 0 }, { -2.2, -4.6 }, { -2.2, -19 }, { 2.2, -19 }, { 2.2, -4.6 } }));
        p.fillRect(QRectF(-2.2, -16.6, 4.4, 12), GOLD);
        p.fillPath(poly({ { 0, 0 }, { -0.9, -1.9 }, { 0.9, -1.9 } }), INK);
        break;
    }
    case Kind::Eraser: {
        p.translate(10, 22);
        p.rotate(45);
        const QPainterPath block = round(-3.4, -14.5, 6.8, 14, 1.5);
        body(p, block);
        p.save();
        p.setClipPath(block);
        p.fillRect(QRectF(-4, -6, 8, 6), PINK);
        p.restore();
        break;
    }
    case Kind::Scissors: {
        for (const int side : { -1, 1 }) {
            QPainterPath blade(QPointF(16 + side * 2.2, 7.5));
            blade.lineTo(16 - side * 2.4, 19.6);
            line(p, blade, 1.6);
            QPainterPath ring;
            ring.addEllipse(QPointF(16 - side * 3.6, 22.2), 2.3, 2.5);
            line(p, ring, 1.4, PINK);
        }
        break;
    }
    case Kind::Band: {
        QPainterPath cross(QPointF(13, 7.5));
        cross.lineTo(13, 18.5);
        cross.moveTo(7.5, 13);
        cross.lineTo(18.5, 13);
        line(p, cross, 1.2);
        QPainterPath box;
        box.addRect(18.5, 18.5, 6, 5);
        line(p, box, 1.1, BLUE);
        break;
    }
    case Kind::Point: {
        QPainterPath ring;
        ring.addEllipse(QPointF(16, 16), 3.2, 3.2);
        QPainterPath ticks;
        for (const auto& [dx, dy] : { std::pair(1, 0), std::pair(-1, 0), std::pair(0, 1), std::pair(0, -1) }) { ticks.moveTo(16 + dx * 6, 16 + dy * 6); ticks.lineTo(16 + dx * 8.6, 16 + dy * 8.6); }
        line(p, ticks, 1.3);
        line(p, ring, 1.5, BLUE);
        break;
    }
    case Kind::Bend: {
        QPainterPath curve(QPointF(8, 22));
        curve.cubicTo(9, 14, 14, 10, 23, 9.5);
        line(p, curve, 1.5, GOLD);
        p.translate(5.5, 4.5);
        turn(p, 90);
        body(p, arrows(5, 2.5));
        break;
    }
    case Kind::Fade: {
        body(p, poly({ { 8, 21.5 }, { 24, 21.5 }, { 24, 10.5 } }));
        QPainterPath dot;
        dot.addEllipse(QPointF(16, 16), 2.2, 2.2);
        body(p, dot, PINK);
        break;
    }
    case Kind::Loop: {
        QPainterPath way(QPointF(10, 16));
        way.quadTo(10, 12.2, 13.6, 12.2);
        way.lineTo(19.5, 12.2);
        way.moveTo(22, 16);
        way.quadTo(22, 19.8, 18.4, 19.8);
        way.lineTo(12.5, 19.8);
        line(p, way, 1.5, BLUE);
        body(p, poly({ { 19.5, 9.4 }, { 23.4, 12.2 }, { 19.5, 15 } }).united(poly({ { 12.5, 17 }, { 8.6, 19.8 }, { 12.5, 22.6 } })), BLUE);
        break;
    }
    case Kind::Seek: {
        QPainterPath stem(QPointF(12, 8.5));
        stem.lineTo(12, 23.5);
        line(p, stem, 1.4);
        body(p, poly({ { 15, 12 }, { 22, 16 }, { 15, 20 } }), GREEN);
        break;
    }
    default: break;
    }
}

QImage picture(Kind k, qreal ratio) {
    QImage image(QSize(SIZE, SIZE) * ratio, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    draw(p, k);
    return image;
}

QCursor of(Kind k) {
    if (k == Kind::Arrow || k == Kind::Count) return QCursor(Qt::ArrowCursor);
    static QHash<int, QCursor> made;        // drawn once, for the sharpest screen
    static qreal drawnFor = 0;
    const qreal ratio = std::max(1.0, qGuiApp ? qGuiApp->devicePixelRatio() : 1.0);
    if (ratio != drawnFor) { made.clear(); drawnFor = ratio; }
    auto it = made.find(int(k));
    if (it == made.end()) it = made.insert(int(k), QCursor(QPixmap::fromImage(picture(k, ratio)), hot(k).x(), hot(k).y()));
    return *it;
}

Kind named(const QString& name) {
    static const QHash<QString, Kind> all { { "pointer", Kind::Pointer }, { "grab", Kind::Grab }, { "grabbing", Kind::Grabbing }, { "copy", Kind::Copy }, { "move", Kind::Move },
                                            { "size-h", Kind::SizeH }, { "size-v", Kind::SizeV }, { "pencil", Kind::Pencil }, { "eraser", Kind::Eraser }, { "scissors", Kind::Scissors },
                                            { "point", Kind::Point }, { "band", Kind::Band }, { "seek", Kind::Seek }, { "loop", Kind::Loop } };
    return all.value(name, Kind::Arrow);
}

} // namespace halfstar::cursors

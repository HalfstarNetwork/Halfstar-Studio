#include "PluginIcons.h"

#include <QPainter>
#include <QPainterPath>
#include <cmath>

namespace halfstar::Icons {

bool drawPlugin(QPainter& p, Id id, const QColor& c) {
    using P = QPointF;
    auto line = [&](std::initializer_list<P> pts) { p.drawPolyline(QPolygonF(QList<P>(pts))); };
    auto dot = [&](P at, double r) { p.save(); p.setPen(Qt::NoPen); p.setBrush(c); p.drawEllipse(at, r, r); p.restore(); };
    auto bar = [&](double x, double y, double w, double h) { p.save(); p.setPen(Qt::NoPen); p.setBrush(c); p.drawRoundedRect(QRectF(x, y, w, h), 0.8, 0.8); p.restore(); };
    auto curve = [&](P a, std::initializer_list<P> rest) {
        QPainterPath path(a);
        for (auto it = rest.begin(); it != rest.end(); it += 3) path.cubicTo(it[0], it[1], it[2]);
        p.drawPath(path);
    };
    switch (id) {
    // ---- Effects ----
    case Id::Eq: curve({ 1.5, 11 }, { { 4, 11 }, { 4, 4 }, { 6.5, 4 }, { 9, 4 }, { 8.5, 10 }, { 11, 10 }, { 12.5, 10 }, { 13, 7 }, { 14.5, 6.5 } }); dot({ 6.5, 4 }, 1.7); dot({ 11, 10 }, 1.7); break;
    case Id::Filter: curve({ 1.5, 6 }, { { 6, 6 }, { 7.5, 6.5 }, { 9, 3.5 }, { 10.5, 6.5 }, { 11, 11 }, { 13.5, 13.5 } }); break;
    case Id::Tune: line({ { 1.5, 12 }, { 5.5, 12 }, { 5.5, 8 }, { 10, 8 }, { 10, 4 }, { 14.5, 4 } }); break;
    case Id::Stereo: line({ { 5, 4.5 }, { 1.5, 8 }, { 5, 11.5 } }); line({ { 11, 4.5 }, { 14.5, 8 }, { 11, 11.5 } }); p.drawLine(P(8, 3), P(8, 13)); break;
    case Id::Compress: line({ { 4.5, 2 }, { 8, 5.5 }, { 11.5, 2 } }); line({ { 4.5, 14 }, { 8, 10.5 }, { 11.5, 14 } }); p.drawLine(P(2, 8), P(14, 8)); break;
    case Id::Limit: p.drawLine(P(2, 3.5), P(14, 3.5)); line({ { 2, 13 }, { 5, 6 }, { 7, 6 }, { 8.5, 10 }, { 10, 6 }, { 12, 6 }, { 14, 13 } }); break;
    case Id::Bands: bar(2, 8, 3, 5.5); bar(6.5, 3, 3, 10.5); bar(11, 6, 3, 7.5); break;
    case Id::Drive: line({ { 1.5, 8 }, { 3, 4 }, { 6.5, 4 }, { 9.5, 12 }, { 13, 12 }, { 14.5, 8 } }); break;
    case Id::Crush: line({ { 1.5, 11 }, { 4, 11 }, { 4, 7 }, { 6.5, 7 }, { 6.5, 3.5 }, { 9.5, 3.5 }, { 9.5, 8 }, { 12, 8 }, { 12, 12.5 }, { 14.5, 12.5 } }); break;
    case Id::Tape: p.drawRoundedRect(QRectF(1.5, 3.5, 13, 9), 1.5, 1.5); p.drawEllipse(P(5.3, 7.6), 1.6, 1.6); p.drawEllipse(P(10.7, 7.6), 1.6, 1.6); p.drawLine(P(5, 12.3), P(11, 12.3)); break;
    case Id::Console: for (int i = 0; i < 3; ++i) { const double x = 3.5 + i * 4.5, y = i == 1 ? 5 : 9.5; p.drawLine(P(x, 2.5), P(x, 13.5)); bar(x - 1.8, y, 3.6, 2.6); } break;
    case Id::Reverb: dot({ 3, 8 }, 1.4); for (int i = 0; i < 3; ++i) { const double r = 4 + i * 3.4; p.drawArc(QRectF(3 - r, 8 - r, 2 * r, 2 * r), -42 * 16, 84 * 16); } break;
    case Id::Delay: bar(2, 3, 2.2, 10); bar(6, 5, 2.2, 6); bar(10, 6.4, 2.2, 3.2); dot({ 14, 8 }, 0.9); break;
    case Id::Chorus: curve({ 1.5, 7 }, { { 4, 1.5 }, { 6, 1.5 }, { 8, 7 }, { 10, 12.5 }, { 12, 12.5 }, { 14.5, 7 } }); curve({ 1.5, 10 }, { { 4, 4.5 }, { 6, 4.5 }, { 8, 10 }, { 10, 15 }, { 12, 15 }, { 14.5, 10 } }); break;
    case Id::Gate: for (int i = 0; i < 4; ++i) bar(1.8 + i * 3.4, i % 2 ? 9.5 : 3, 2.2, i % 2 ? 4 : 10.5); break;
    case Id::Pump: curve({ 1.5, 3.5 }, { { 2, 14 }, { 4, 4 }, { 8, 3.5 } }); curve({ 8, 3.5 }, { { 8.5, 14 }, { 10.5, 4 }, { 14.5, 3.5 } }); break;
    case Id::Speed: p.drawArc(QRectF(2, 3, 12, 12), -20 * 16, 220 * 16); p.drawLine(P(8, 9), P(11, 5.5)); dot({ 8, 9 }, 1.2); break;
    case Id::Halo: p.drawEllipse(P(8, 8), 6, 2.4); p.drawEllipse(P(8, 8), 2.4, 6); break;
    case Id::DeEss: curve({ 11.5, 4.5 }, { { 10, 2.5 }, { 5, 2.5 }, { 5, 5.5 }, { 5, 8.5 }, { 11.5, 7.5 }, { 11.5, 10.7 }, { 11.5, 14 }, { 6, 13.8 }, { 4.5, 11.5 } }); break;
    case Id::Transient: line({ { 1.5, 12.5 }, { 4, 12.5 }, { 5.5, 2.5 }, { 7.5, 8 } }); curve({ 7.5, 8 }, { { 9, 10.5 }, { 11, 12 }, { 14.5, 12.5 } }); break;
    case Id::Phaser: for (int i = 0; i < 3; ++i) curve({ 1.5, 5.0 + i * 3 }, { { 5, 1.0 + i * 3 }, { 5, 9.0 + i * 3 }, { 8, 5.0 + i * 3 }, { 11, 1.0 + i * 3 }, { 11, 9.0 + i * 3 }, { 14.5, 5.0 + i * 3 } }); break;
    case Id::Tremolo: for (int i = 0; i < 6; ++i) { static const double h[] = { 3, 8, 12, 8, 3, 8 }; bar(1.6 + i * 2.3, 8 - h[i] / 2, 1.4, h[i]); } break;
    case Id::Repeat: bar(1.5, 3, 4.5, 10); for (int i = 0; i < 3; ++i) bar(7.5 + i * 2.7, 3, 1.5, 10 - i * 2.2); break;
    case Id::Vinyl: p.drawEllipse(P(8, 8), 6.2, 6.2); p.drawArc(QRectF(4.4, 4.4, 7.2, 7.2), 20 * 16, 70 * 16); p.drawArc(QRectF(4.4, 4.4, 7.2, 7.2), 200 * 16, 70 * 16); dot({ 8, 8 }, 1.6); break;
    // ---- Instruments ----
    case Id::Bass: curve({ 1.5, 4 }, { { 3, 14 }, { 5, 14 }, { 6.5, 8.5 }, { 8, 3 }, { 10, 12 }, { 14.5, 12 } }); break;
    case Id::Bell: { QPainterPath b(P(3, 11.5)); b.cubicTo(5, 9.5, 3.8, 3, 8, 3); b.cubicTo(12.2, 3, 11, 9.5, 13, 11.5); b.closeSubpath(); p.drawPath(b); dot({ 8, 13.6 }, 1.1); break; }
    case Id::Strings: for (int i = 0; i < 4; ++i) p.drawLine(P(3.5 + i * 3, 2.5), P(3.5 + i * 3, 13.5)); p.drawLine(P(1.5, 10.5), P(14.5, 5.5)); break;
    case Id::Macro: p.drawEllipse(P(8, 8), 5.6, 5.6); p.drawLine(P(8, 8), P(11.2, 4.8)); dot({ 8, 8 }, 1.1); break;
    case Id::Lyrics: p.drawLine(P(1.5, 3), P(9, 3)); p.drawLine(P(1.5, 6.5), P(7, 6.5)); p.drawLine(P(1.5, 10), P(5, 10)); p.drawRoundedRect(QRectF(P(9.5, 5.5), P(13.5, 11)), 2, 2); p.drawLine(P(11.5, 13), P(11.5, 15)); p.drawArc(QRectF(P(8, 6.5), P(15, 13.2)), 200 * 16, 140 * 16); break;
    case Id::Score: for (int i = 0; i < 4; ++i) p.drawLine(P(1.5, 4 + i * 2.7), P(14.5, 4 + i * 2.7)); p.save(); p.setPen(Qt::NoPen); p.setBrush(c); p.drawEllipse(P(6.5, 10.8), 2.2, 1.7); p.restore(); p.drawLine(P(8.5, 10.5), P(8.5, 2)); break;
    case Id::Saw: line({ { 1.5, 12 }, { 5.8, 4 }, { 5.8, 12 }, { 10.1, 4 }, { 10.1, 12 }, { 14.4, 4 }, { 14.4, 12 } }); break;
    default: return false;
    }
    return true;
}

} // namespace halfstar::Icons

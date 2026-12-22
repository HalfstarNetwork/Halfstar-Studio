#include "AnalogIcons.h"
#include "Theme.h"

#include <QPainterPath>
#include <cmath>

namespace halfstar::Icons {

namespace {

using P = QPointF;
using R = QRectF;

QBrush down(const R& r, std::initializer_list<std::pair<double, QColor>> stops) {
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    for (const auto& [at, c] : stops) g.setColorAt(at, c);
    return g;
}
QBrush across(const R& r, std::initializer_list<std::pair<double, QColor>> stops) {
    QLinearGradient g(r.topLeft(), r.topRight());
    for (const auto& [at, c] : stops) g.setColorAt(at, c);
    return g;
}
QBrush lens(P at, double radius, const QColor& light, const QColor& middle, const QColor& edge) {
    QRadialGradient g(at, radius, at - P(radius * 0.3, radius * 0.4));
    g.setColorAt(0, light);
    g.setColorAt(0.5, middle);
    g.setColorAt(1, edge);
    return g;
}
QBrush steel(const R& r) { return down(r, { { 0, "#f7f8fa" }, { 0.45, "#c3c7cd" }, { 0.55, "#979ca4" }, { 1, "#d3d6db" } }); }
QBrush dark(const R& r) { return down(r, { { 0, "#5d6169" }, { 0.5, "#33363c" }, { 1, "#1d1f23" } }); }
QBrush paper(const R& r) { return down(r, { { 0, "#fffdf6" }, { 1, "#ddd8c8" } }); }
const QColor INK(0, 0, 0, 150), LINE(0, 0, 0, 95), SHINE(255, 255, 255, 170);

QPainterPath poly(std::initializer_list<P> points) {
    QPainterPath path;
    bool first = true;
    for (const P& at : points) { if (first) path.moveTo(at); else path.lineTo(at); first = false; }
    path.closeSubpath();
    return path;
}
QPainterPath box(const R& r, double radius) { QPainterPath path; path.addRoundedRect(r, radius, radius); return path; }

struct Pen {
    QPainter& p;
    // An object: its material, a thin dark edge
    void piece(const QPainterPath& shape, const QBrush& of, double edge = 0.6) const {
        p.setPen(edge > 0 ? QPen(INK, edge, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin) : Qt::NoPen);
        p.setBrush(of);
        p.drawPath(shape);
    }
    void piece(const R& r, double radius, const QBrush& of, double edge = 0.6) const { piece(box(r, radius), of, edge); }
    void ball(P at, double radius, const QBrush& of, double edge = 0.6) const { QPainterPath path; path.addEllipse(at, radius, radius); piece(path, of, edge); }
    void line(P a, P b, const QBrush& of, double width) const { p.setPen(QPen(of, width, Qt::SolidLine, Qt::RoundCap)); p.drawLine(a, b); }
    // A rod: dark around, then its colour, then light on top
    void rod(P a, P b, const QColor& of, double width) const {
        line(a, b, INK, width + 0.8);
        line(a, b, of, width);
        line(a - P(0, width * 0.22), b - P(0, width * 0.22), QColor(255, 255, 255, 110), width * 0.28);
    }
    void shadow(P at, double w, double h) const {
        QRadialGradient g(P(0, 0), 1);
        g.setColorAt(0, QColor(0, 0, 0, 110));
        g.setColorAt(1, QColor(0, 0, 0, 0));
        p.save();
        p.translate(at);
        p.scale(w, h);
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawEllipse(P(0, 0), 1, 1);
        p.restore();
    }
};

} // namespace

bool drawObject(QPainter& p, Id id, const QColor& c) {
    p.setRenderHint(QPainter::Antialiasing);
    const Pen d { p };
    switch (id) {
    // --- Transport: lamps behind coloured glass ---
    case Id::Play: {
        const QPainterPath path = poly({ { 4, 2.6 }, { 13.6, 8 }, { 4, 13.4 } });
        d.piece(path, down(R(4, 2, 10, 12), { { 0, "#b9e6c0" }, { 0.45, "#4db163" }, { 1, "#1d6b30" } }), 0.8);
        d.piece(poly({ { 5, 4.2 }, { 10.8, 7.5 }, { 5, 7.5 } }), QColor(255, 255, 255, 90), 0);
        return true;
    }
    case Id::Stop:
        d.piece(R(3.4, 3.4, 9.2, 9.2), 1.4, down(R(3, 3, 10, 10), { { 0, "#ffffff" }, { 0.45, "#d8d9dc" }, { 1, "#8c9097" } }), 0.8);
        d.piece(R(4.4, 4.2, 7.2, 3.2), 0.9, QColor(255, 255, 255, 120), 0);
        return true;
    case Id::Record:
        d.ball({ 8, 8 }, 5.6, steel(R(2, 2, 12, 12)), 0.7);
        d.ball({ 8, 8 }, 4.2, lens({ 8, 8 }, 4.2, "#f0a39c", "#cf2f2b", "#6f0d0f"), 0.5);
        d.piece([] { QPainterPath e; e.addEllipse(P(7, 5.9), 1.9, 1); return e; }(), QColor(255, 255, 255, 130), 0);
        return true;
    // --- Gear of a studio ---
    case Id::Headphones: {
        QPainterPath band;
        band.moveTo(2.9, 10);
        band.arcTo(R(2.9, 2, 10.2, 11.4), 170, -160);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(INK, 2.6, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(band);
        p.setPen(QPen(steel(R(2, 2, 12, 9)), 1.6, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(band);
        for (const double x : { 1.3, 10.9 }) d.piece(R(x, 8.2, 3.8, 6.2), 1.6, dark(R(x, 8, 4, 6)), 0.7);
        for (const double x : { 2.3, 13.0 }) d.line({ x, 9.8 }, { x, 12.4 }, QColor(255, 255, 255, 90), 0.6);
        return true;
    }
    case Id::Mic: {
        d.shadow({ 8, 14.7 }, 4.5, 0.9);
        d.rod({ 8, 10.4 }, { 8, 13.8 }, "#8b9098", 1);
        d.piece(R(4.8, 13.4, 6.4, 1.4), 0.7, dark(R(4, 13, 7, 2)), 0.5);
        const R r(4.7, 0.9, 6.6, 9.8);
        d.piece(r, 3.3, across(r, { { 0, "#7e838b" }, { 0.35, "#f1f2f4" }, { 1, "#6b7078" } }), 0.7);
        for (const double y : { 2.9, 4.3, 5.7 }) d.line({ 5.7, y }, { 10.3, y }, LINE, 0.6);
        d.piece(R(4.7, 6.7, 6.6, 1.5), 0, QColor("#33363c"), 0.3);
        d.ball({ 8, 9.3 }, 0.6, QColor("#48cf5f"), 0);
        return true;
    }
    case Id::Mute:
    case Id::Solo: {
        d.ball({ 8, 8 }, 6.9, steel(R(1, 1, 14, 14)), 0.7);
        d.ball({ 8, 8 }, 5.2, lens({ 8, 8 }, 5.2, "#7a7e86", "#484c53", "#202226"), 0.4);
        d.ball({ 8, 8 }, 2.2, steel(R(6, 6, 4, 4)), 0.4);
        // Crossed out only when it is silent
        if (id == Id::Mute && c.rgb() == Theme::c().accent.rgb()) d.rod({ 2.6, 13.4 }, { 13.4, 2.6 }, "#e2443f", 1.9);
        return true;
    }
    case Id::Mixer:
        d.piece(R(1, 1.2, 14, 13.6), 1.4, down(R(1, 1, 14, 14), { { 0, "#b4b9c1" }, { 1, "#6d727b" } }), 0.7);
        for (int k = 0; k < 3; ++k) {
            const double x = 4.1 + k * 3.9, y = std::initializer_list<double> { 9.6, 4.6, 7.4 }.begin()[k];
            d.line({ x, 3.2 }, { x, 12.8 }, QColor(20, 21, 24), 1.1);
            const R cap(x - 1.65, y - 1.1, 3.3, 2.7);
            d.piece(cap, 0.5, down(cap, { { 0, "#ffffff" }, { 1, "#d5d8dd" } }), 0.6);
            d.line({ x - 1, y + 0.2 }, { x + 1, y + 0.2 }, QColor("#c92f2c"), 0.8);
        }
        return true;
    case Id::Piano: {
        const R r(1.6, 2.6, 12.8, 11.2);
        d.piece(r, 1, down(r, { { 0, "#d9d5c8" }, { 0.25, "#fffdf5" }, { 0.9, "#f1ecdd" }, { 1, "#b8b19d" } }), 0.8);
        for (const double x : { 5.87, 10.13 }) d.line({ x, 3 }, { x, 13.4 }, LINE, 0.7);
        for (const double x : { 4.7, 8.96 }) d.piece(R(x, 2.6, 2.4, 6.6), 0.4, down(R(x, 2, 2, 7), { { 0, "#17181b" }, { 0.8, "#3d4047" }, { 1, "#0e0f11" } }), 0.4);
        return true;
    }
    case Id::Grid: {
        const char* lit[9] = { "#ffb14a", "#8d929b", "#8d929b", "#8d929b", "#8d929b", "#8d929b", "#8d929b", "#8d929b", "#8d929b" };
        d.piece(R(1, 1, 14, 14), 1.5, dark(R(1, 1, 14, 14)), 0.7);
        for (int k = 0; k < 9; ++k) { const R pad(2.5 + k % 3 * 3.8, 2.5 + k / 3 * 3.8, 3.3, 3.3); const QColor on(lit[k]); d.piece(pad, 0.7, down(pad, { { 0, on.lighter(135) }, { 1, on.darker(125) } }), 0.4); }
        return true;
    }
    case Id::Song: {      // a reel of tape
        d.ball({ 8, 8 }, 6.8, steel(R(1, 1, 14, 14)), 0.7);
        for (int k = 0; k < 3; ++k) { const double a = -M_PI / 2 + k * 2 * M_PI / 3; d.ball(P(8 + 3.9 * std::cos(a), 8 + 3.9 * std::sin(a)), 1.75, QColor("#26282c"), 0.4); }
        d.ball({ 8, 8 }, 1.6, dark(R(6, 6, 4, 4)), 0.4);
        return true;
    }
    case Id::Wave: {      // the screen of an oscilloscope
        const R r(1.2, 2.4, 13.6, 11.2);
        d.piece(r, 1.8, dark(r), 0.7);
        d.piece(r.adjusted(1.2, 1.2, -1.2, -1.2), 1, lens({ 8, 8 }, 7, "#1f5a38", "#10371f", "#071a0f"), 0.4);
        QPainterPath wave(P(3, 8));
        wave.cubicTo(4.6, 2.6, 5.8, 2.6, 8, 8);
        wave.cubicTo(10.2, 13.4, 11.4, 13.4, 13, 8);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(90, 255, 140, 90), 2.2)); p.drawPath(wave);
        p.setPen(QPen(QColor("#b4ffcb"), 0.9)); p.drawPath(wave);
        return true;
    }
    case Id::Plugin: {     // a jack
        p.save();
        p.translate(8, 8);
        p.rotate(45);
        d.piece(R(-2.2, 0.4, 4.4, 6.8), 1.1, dark(R(-2, 0, 4, 7)), 0.6);
        d.piece(R(-2.6, -0.9, 5.2, 1.7), 0.5, across(R(-3, 0, 6, 1), { { 0, "#f7dc8b" }, { 1, "#a8770f" } }), 0.5);
        d.piece(R(-1.2, -5.6, 2.4, 4.8), 0.3, across(R(-1.2, 0, 2.4, 1), { { 0, "#fff0bd" }, { 0.5, "#e0b23d" }, { 1, "#94680a" } }), 0.5);
        d.line({ -1.1, -3.9 }, { 1.1, -3.9 }, QColor("#26272b"), 0.7);
        d.ball({ 0, -6.3 }, 1.3, across(R(-1.2, 0, 2.4, 1), { { 0, "#fff0bd" }, { 1, "#94680a" } }), 0.5);
        p.restore();
        return true;
    }
    case Id::Midi:
        d.ball({ 8, 8 }, 6.8, steel(R(1, 1, 14, 14)), 0.7);
        d.ball({ 8, 8 }, 5.3, lens({ 8, 8 }, 5.3, "#3f4349", "#26282c", "#111214"), 0.4);
        for (int i = 0; i < 5; ++i) { const double a = M_PI + i * M_PI / 4; d.ball(P(8 + 3.3 * std::cos(a), 8.4 + 3.3 * std::sin(a)), 0.85, QColor("#e0b23d"), 0.3); }
        return true;
    case Id::Macro: case Id::Tune: {      // a knob
        d.shadow({ 8, 9.4 }, 7, 6.2);
        d.ball({ 8, 7.8 }, 6.2, steel(R(1, 1, 14, 14)), 0.7);
        d.ball({ 8, 7.8 }, 4.5, lens({ 8, 7.8 }, 4.5, "#5e636b", "#34373d", "#1b1d20"), 0.4);
        d.line({ 8, 7.4 }, { 10.4, 4.4 }, QColor("#ffffff"), 1.1);
        return true;
    }
    case Id::Tape: case Id::Capture: {    // a cassette
        const R r(0.9, 3, 14.2, 10);
        d.piece(r, 1.2, dark(r), 0.7);
        d.piece(R(2.4, 4.2, 11.2, 5.6), 0.5, down(r, { { 0, "#e4e2da" }, { 1, "#b9b6aa" } }), 0.4);
        d.piece(R(2.4, 4.2, 11.2, 1.3), 0.3, QColor("#8d8a80"), 0);
        d.piece(R(4.1, 6.2, 7.8, 2.8), 1.3, QColor("#2b2d31"), 0.3);
        for (const double x : { 5.7, 10.3 }) d.ball({ x, 7.6 }, 0.95, QColor("#f4f5f7"), 0.3);
        d.piece(poly({ { 4.4, 13 }, { 5.2, 10.8 }, { 10.8, 10.8 }, { 11.6, 13 } }), QColor("#1b1d20"), 0.4);
        if (id == Id::Capture) d.ball({ 13.2, 12 }, 2, lens({ 13.2, 12 }, 2, "#f0a39c", "#cf2f2b", "#6f0d0f"), 0.5);
        return true;
    }
    case Id::Vinyl:
        d.ball({ 8, 8 }, 6.9, lens({ 8, 8 }, 6.9, "#4a4d53", "#1e2023", "#0b0c0d"), 0.6);
        for (const double r : { 5.6, 4.6, 3.6 }) { p.setBrush(Qt::NoBrush); p.setPen(QPen(QColor(255, 255, 255, 38), 0.4)); p.drawEllipse(P(8, 8), r, r); }
        d.ball({ 8, 8 }, 2.5, down(R(5, 5, 6, 6), { { 0, "#d9dce1" }, { 1, "#8b9098" } }), 0.4);
        d.ball({ 8, 8 }, 0.6, QColor("#f4f5f7"), 0);
        return true;
    default: break;
    }
    return false;
}

QImage engrave(const QImage& shape, const QColor& c) {
    const int px = shape.width();
    const auto filled = [&](const QBrush& of) {
        QImage out = shape;
        QPainter p(&out);
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(out.rect(), of);
        return out;
    };
    QLinearGradient light(0, px * 0.15, 0, px * 0.85);
    light.setColorAt(0, c.lighter(c.lightness() > 200 ? 100 : 150));
    light.setColorAt(0.5, c);
    light.setColorAt(1, c.darker(150));
    QImage out(shape.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    const double unit = px / 16.0;
    p.setOpacity(0.7);
    p.drawImage(QPointF(0, 0.8 * unit), filled(Qt::black));
    p.setOpacity(0.35);
    p.drawImage(QPointF(0, -0.45 * unit), filled(Qt::white));
    p.setOpacity(1);
    p.drawImage(0, 0, filled(light));
    return out;
}

} // namespace halfstar::Icons

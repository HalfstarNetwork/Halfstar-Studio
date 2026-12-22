#include "PluginIcons.h"

#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>
#include <utility>

namespace halfstar::Icons {

// Lines only, that say what happens to the sound. What comes second is lighter
bool drawPlugin(QPainter& p, Id id, const QColor& c) {
    using P = QPointF;
    const auto line = [&](std::initializer_list<P> pts) { p.drawPolyline(QPolygonF(QList<P>(pts))); };
    const auto curve = [&](P a, std::initializer_list<P> rest) {
        QPainterPath path(a);
        for (auto it = rest.begin(); it != rest.end(); it += 3) path.cubicTo(it[0], it[1], it[2]);
        p.drawPath(path);
    };
    const auto ring = [&](P at, double r) { p.drawEllipse(at, r, r); };
    const auto dot = [&](P at, double r) { p.save(); p.setPen(Qt::NoPen); p.setBrush(c); p.drawEllipse(at, r, r); p.restore(); };
    const auto lighter = [&](double how, const auto& what) { p.save(); p.setOpacity(p.opacity() * how); what(); p.restore(); };
    // A wave: height at each place, 0 in the middle
    const auto wave = [&](double from, double to, double middle, const auto& height) {
        QPainterPath path;
        for (int k = 0; k <= 48; ++k) { const double t = k / 48.0; const P at(from + (to - from) * t, middle - height(t)); if (k) path.lineTo(at); else path.moveTo(at); }
        p.drawPath(path);
    };
    const auto sine = [](double turns, double high, double shift = 0) { return [=](double t) { return high * std::sin((t * turns + shift) * 2 * M_PI); }; };
    const auto arc = [&](P at, double r, double from, double span) { p.drawArc(QRectF(at.x() - r, at.y() - r, 2 * r, 2 * r), int(from * 16), int(span * 16)); };
    switch (id) {
    // ---- Tone ----
    case Id::Eq:
        lighter(0.4, [&] { line({ { 1.5, 8 }, { 14.5, 8 } }); });
        curve({ 1.5, 8 }, { { 3.5, 8 }, { 3.5, 3.5 }, { 5.5, 3.5 }, { 7.5, 3.5 }, { 8, 12 }, { 10.3, 12 }, { 12.3, 12 }, { 12.3, 8 }, { 14.5, 8 } });
        break;
    case Id::ParEq:
        curve({ 1.5, 9.5 }, { { 3.5, 9.5 }, { 3.6, 4 }, { 5.6, 4 }, { 7.8, 4 }, { 8, 11.5 }, { 10.4, 11.5 }, { 12.4, 11.5 }, { 12.6, 7 }, { 14.5, 7 } });
        p.setBrush(QBrush(c)); dot({ 5.6, 4 }, 1.4); dot({ 10.4, 11.5 }, 1.4); break;
    case Id::DynEq:
        lighter(0.4, [&] { curve({ 1.5, 9 }, { { 5, 9 }, { 5.4, 2.5 }, { 8, 2.5 }, { 10.6, 2.5 }, { 11, 9 }, { 14.5, 9 } }); });
        curve({ 1.5, 9 }, { { 5, 9 }, { 5.6, 6 }, { 8, 6 }, { 10.4, 6 }, { 11, 9 }, { 14.5, 9 } });
        line({ { 8, 13.6 }, { 8, 9.4 } }); line({ { 6.4, 11 }, { 8, 9.4 }, { 9.6, 11 } }); break;
    case Id::Filter:
        curve({ 1.5, 6 }, { { 5.5, 6 }, { 7, 6 }, { 8.6, 3.6 }, { 10, 1.8 }, { 10.8, 9.5 }, { 14.5, 13.5 } });
        lighter(0.4, [&] { line({ { 1.5, 13.5 }, { 14.5, 13.5 } }); }); break;
    case Id::Tune:
        lighter(0.4, [&] { wave(1.5, 14.5, 8, [](double t) { return -4.6 + 9.2 * t + 1.1 * std::sin(t * 12); }); });
        line({ { 1.5, 12.2 }, { 5.8, 12.2 }, { 5.8, 8 }, { 10.2, 8 }, { 10.2, 3.8 }, { 14.5, 3.8 } }); break;
    case Id::Stereo: ring({ 5.8, 8 }, 4.2); ring({ 10.2, 8 }, 4.2); break;
    case Id::Smooth:
        lighter(0.4, [&] { line({ { 1.5, 9 }, { 3.6, 7.5 }, { 5, 2.5 }, { 6.4, 8 }, { 8, 9 }, { 9.4, 4 }, { 10.8, 9.4 }, { 14.5, 11.5 } }); });
        curve({ 1.5, 9.6 }, { { 5, 6.4 }, { 9, 7.4 }, { 14.5, 11.9 } }); break;
    case Id::Denoise:
        lighter(0.5, [&] { line({ { 1.5, 8 }, { 2.4, 5 }, { 3.3, 11 }, { 4.2, 4 }, { 5.1, 12 }, { 6, 6 }, { 6.8, 8 } }); });
        wave(6.8, 14.5, 8, sine(1, 3)); break;
    case Id::Needle: arc({ 8, 11.6 }, 6.6, 25, 130); line({ { 8, 11.6 }, { 8, 6.6 } }); dot({ 8, 11.6 }, 1); lighter(0.5, [&] { line({ { 4.1, 8.2 }, { 4.8, 8.9 } }); line({ { 11.9, 8.2 }, { 11.2, 8.9 } }); }); break;
    case Id::Trim: line({ { 2, 5 }, { 14, 5 } }); line({ { 2, 11 }, { 14, 11 } }); p.setBrush(Qt::NoBrush); line({ { 10, 3 }, { 10, 7 } }); line({ { 5.5, 9 }, { 5.5, 13 } }); break;
    // ---- Dynamics ----
    case Id::Compress:
        line({ { 5.4, 3.6 }, { 8, 6.2 }, { 10.6, 3.6 } }); line({ { 8, 1.5 }, { 8, 6.2 } });
        line({ { 5.4, 12.4 }, { 8, 9.8 }, { 10.6, 12.4 } }); line({ { 8, 14.5 }, { 8, 9.8 } });
        lighter(0.45, [&] { line({ { 2, 8 }, { 14, 8 } }); }); break;
    case Id::Limit:
        line({ { 1.5, 4 }, { 14.5, 4 } });
        lighter(0.6, [&] { wave(1.5, 14.5, 9.4, [](double t) { return std::clamp(5.4 * std::sin(t * 6 * M_PI) * (0.45 + t), -4.2, 4.2); }); }); break;
    case Id::Clip: wave(1.5, 14.5, 8, [](double t) { return std::clamp(7.6 * std::sin(t * 4 * M_PI), -3.8, 3.8); }); lighter(0.35, [&] { wave(1.5, 14.5, 8, sine(2, 6.2)); }); break;
    case Id::Ride: lighter(0.4, [&] { for (int k = 0; k < 6; ++k) { const double h = std::initializer_list<double> { 2, 5, 3, 6, 2.5, 4 }.begin()[k]; line({ { 2.5 + k * 2.2, 13.5 }, { 2.5 + k * 2.2, 13.5 - h } }); } }); curve({ 1.5, 5 }, { { 4.5, 2 }, { 6, 7 }, { 8.6, 5 }, { 11, 3.2 }, { 12, 5 }, { 14.5, 4 } }); break;
    case Id::Bands: for (int k = 0; k < 3; ++k) { const double x = 1.5 + k * 4.33, top = std::initializer_list<double> { 6, 3, 7.5 }.begin()[k]; curve({ x, 12.5 }, { { x + 1.2, 12.5 }, { x + 0.8, top }, { x + 2.17, top }, { x + 3.5, top }, { x + 3.1, 12.5 }, { x + 4.33, 12.5 } }); } break;
    case Id::DeEss:
        curve({ 10.6, 4.6 }, { { 9.8, 2.6 }, { 5.4, 2.6 }, { 5.4, 5.4 }, { 5.4, 8.4 }, { 10.8, 7.6 }, { 10.8, 10.7 }, { 10.8, 13.6 }, { 6, 13.6 }, { 5, 11.4 } });
        lighter(0.45, [&] { line({ { 12.6, 3 }, { 12.6, 6 } }); line({ { 14.4, 3.8 }, { 14.4, 5.2 } }); }); break;
    case Id::Transient: line({ { 1.5, 12.5 }, { 3.8, 12.5 }, { 5, 2.5 }, { 6.6, 8 } }); curve({ 6.6, 8 }, { { 7.6, 11 }, { 10, 12.3 }, { 14.5, 12.5 } }); break;
    case Id::Drum: p.drawEllipse(P(8, 5), 5.8, 2.2); line({ { 2.2, 5 }, { 2.2, 11 } }); line({ { 13.8, 5 }, { 13.8, 11 } }); p.drawArc(QRectF(2.2, 8.8, 11.6, 4.4), 180 * 16, 180 * 16); lighter(0.5, [&] { line({ { 2.4, 7 }, { 5, 12.8 }, { 8, 7.4 }, { 11, 12.8 }, { 13.6, 7 } }); }); break;
    // ---- Drive and character ----
    case Id::Drive: lighter(0.35, [&] { line({ { 2, 14 }, { 14, 2 } }); }); curve({ 2, 13.5 }, { { 6.5, 13.5 }, { 6, 10.5 }, { 8, 8 }, { 10, 5.5 }, { 9.5, 2.5 }, { 14, 2.5 } }); break;
    case Id::Amp: p.drawRoundedRect(QRectF(2, 2, 12, 12), 1.6, 1.6); ring({ 8, 9.2 }, 3.2); lighter(0.6, [&] { ring({ 8, 9.2 }, 1); }); line({ { 4.4, 4.2 }, { 6, 4.2 } }); break;
    case Id::Crush: line({ { 1.5, 8 }, { 3, 8 }, { 3, 5 }, { 4.8, 5 }, { 4.8, 3 }, { 6.6, 3 }, { 6.6, 5.6 }, { 8, 5.6 }, { 8, 9.4 }, { 9.6, 9.4 }, { 9.6, 13 }, { 11.4, 13 }, { 11.4, 11 }, { 13, 11 }, { 13, 8 }, { 14.5, 8 } }); break;
    case Id::Tape: p.drawRoundedRect(QRectF(1.5, 3.5, 13, 9), 1.4, 1.4); ring({ 5.4, 7.4 }, 1.5); ring({ 10.6, 7.4 }, 1.5); lighter(0.55, [&] { line({ { 5.4, 5.9 }, { 10.6, 5.9 } }); line({ { 4.6, 12.3 }, { 5.4, 10.6 }, { 10.6, 10.6 }, { 11.4, 12.3 } }); }); break;
    case Id::Console: for (int k = 0; k < 3; ++k) { const double x = 3.5 + k * 4.5, y = std::initializer_list<double> { 10, 5.4, 8 }.begin()[k]; lighter(0.45, [&] { line({ { x, 2.2 }, { x, 13.8 } }); }); line({ { x - 1.6, y }, { x + 1.6, y } }); } break;
    case Id::Vocoder: for (int k = 0; k < 7; ++k) { const double h = std::initializer_list<double> { 1.4, 3.4, 5.6, 2.6, 4.6, 3, 1.4 }.begin()[k]; line({ { 2 + k * 2.0, 8 - h }, { 2 + k * 2.0, 8 + h } }); } break;
    case Id::Vinyl: ring({ 8, 8 }, 6.3); ring({ 8, 8 }, 1.9); lighter(0.5, [&] { arc({ 8, 8 }, 4.1, 20, 65); arc({ 8, 8 }, 4.1, 200, 65); }); break;
    // ---- Space ----
    case Id::Reverb: dot({ 3, 8 }, 1); arc({ 3, 8 }, 3.8, -45, 90); lighter(0.7, [&] { arc({ 3, 8 }, 7, -42, 84); }); lighter(0.4, [&] { arc({ 3, 8 }, 10.4, -38, 76); }); break;
    case Id::Room: line({ { 2, 2.5 }, { 5.6, 5.2 }, { 5.6, 10.8 }, { 2, 13.5 } }); line({ { 14, 2.5 }, { 10.4, 5.2 }, { 10.4, 10.8 }, { 14, 13.5 } }); lighter(0.6, [&] { line({ { 5.6, 5.2 }, { 10.4, 5.2 } }); line({ { 5.6, 10.8 }, { 10.4, 10.8 } }); }); break;
    case Id::Delay: for (int k = 0; k < 4; ++k) lighter(1 - k * 0.22, [&] { const double h = 5.4 - k * 1.35; line({ { 2.5 + k * 3.7, 8 - h }, { 2.5 + k * 3.7, 8 + h } }); }); break;
    case Id::Echo: for (int k = 0; k < 3; ++k) lighter(1 - k * 0.3, [&] { ring({ 4.4 + k * 3.2, 8 }, 3.2 - k * 0.55); }); break;
    case Id::Chorus: wave(1.5, 14.5, 6.8, sine(1.25, 3.4)); lighter(0.5, [&] { wave(1.5, 14.5, 9.2, sine(1.25, 3.4, -0.08)); }); break;
    case Id::Double: for (const double y : { 5.2, 10.8 }) lighter(y > 8 ? 0.55 : 1, [&] { wave(1.5, 14.5, y, sine(2, 1.9)); }); break;
    case Id::Phaser: for (int k = 0; k < 3; ++k) lighter(1 - k * 0.28, [&] { wave(1.5, 14.5, 4.6 + k * 3.4, sine(1, 2)); }); break;
    case Id::Shift: lighter(0.45, [&] { wave(1.5, 14.5, 11, sine(1.5, 2)); }); wave(1.5, 9.4, 5, sine(1.5, 2)); line({ { 12.4, 8 }, { 12.4, 2 } }); line({ { 10.4, 4 }, { 12.4, 2 }, { 14.4, 4 } }); break;
    case Id::Halo: p.drawEllipse(P(8, 8), 6.4, 2.6); lighter(0.65, [&] { p.drawEllipse(P(8, 8), 2.6, 6.4); }); break;
    case Id::Shimmer: for (const auto& [at, r] : { std::pair(P(6.4, 9), 5.0), { P(12.4, 3.8), 2.4 } }) { QPainterPath s(at - P(0, r)); const double k = r * 0.16; s.quadTo(at + P(k, -k), at + P(r, 0)); s.quadTo(at + P(k, k), at + P(0, r)); s.quadTo(at + P(-k, k), at - P(r, 0)); s.quadTo(at + P(-k, -k), at - P(0, r)); p.drawPath(s); } break;
    case Id::Rotor: ring({ 8, 8 }, 6.2); arc({ 8, 8 }, 3.4, 20, 130); arc({ 8, 8 }, 3.4, 200, 130); dot({ 8, 8 }, 0.9); break;
    case Id::Fork: line({ { 5.2, 1.8 }, { 5.2, 6.4 } }); line({ { 10.8, 1.8 }, { 10.8, 6.4 } }); p.drawArc(QRectF(5.2, 3.6, 5.6, 5.6), 180 * 16, 180 * 16); line({ { 8, 9.2 }, { 8, 14.2 } }); lighter(0.5, [&] { arc({ 8, 4 }, 6, 150, 60); arc({ 8, 4 }, 6, -30, 60); }); break;
    // ---- Rhythm ----
    case Id::Gate: line({ { 1.5, 12.5 }, { 3, 12.5 }, { 3, 3.5 }, { 6, 3.5 }, { 6, 12.5 }, { 8.6, 12.5 }, { 8.6, 3.5 }, { 11.6, 3.5 }, { 11.6, 12.5 }, { 14.5, 12.5 } }); break;
    case Id::Pump: for (const double x : { 1.5, 8.0 }) { line({ { x, 3.5 }, { x + 0.7, 12.5 } }); curve({ x + 0.7, 12.5 }, { { x + 2.2, 7 }, { x + 3.6, 3.5 }, { x + 6.5, 3.5 } }); } break;
    case Id::Speed: arc({ 8, 9.4 }, 6.3, -25, 230); line({ { 8, 9.4 }, { 11, 5.8 } }); dot({ 8, 9.4 }, 1); break;
    case Id::Tremolo: for (int k = 0; k < 7; ++k) { const double h = std::initializer_list<double> { 1, 3.4, 5.4, 3.4, 1, 3.4, 5.4 }.begin()[k]; lighter(0.45 + h / 10, [&] { line({ { 2 + k * 2.0, 8 - h }, { 2 + k * 2.0, 8 + h } }); }); } break;
    case Id::Repeat: p.drawRoundedRect(QRectF(1.5, 4, 4.6, 8), 1, 1); lighter(0.7, [&] { p.drawRoundedRect(QRectF(8, 4, 2.6, 8), 0.9, 0.9); }); lighter(0.5, [&] { line({ { 12.4, 4.4 }, { 12.4, 11.6 } }); line({ { 14.4, 4.4 }, { 14.4, 11.6 } }); }); break;
    // ---- Instruments ----
    case Id::Bass: wave(1.5, 14.5, 8, [](double t) { return 6.2 * std::sin(std::pow(t, 0.55) * 7.4) * std::exp(-2.2 * t); }); break;
    case Id::Bell: { QPainterPath b(P(3, 11.6)); b.cubicTo(5, 9.6, 3.8, 3, 8, 3); b.cubicTo(12.2, 3, 11, 9.6, 13, 11.6); b.closeSubpath(); p.drawPath(b); p.drawArc(QRectF(6.6, 11.6, 2.8, 2.8), 180 * 16, 180 * 16); line({ { 8, 1.6 }, { 8, 3 } }); break; }
    case Id::Strings: for (int k = 0; k < 4; ++k) lighter(1 - k * 0.15, [&] { line({ { 3.5 + k * 3, 2 }, { 3.5 + k * 3, 14 } }); }); line({ { 1.5, 10.8 }, { 14.5, 5.2 } }); break;
    case Id::Macro: arc({ 8, 8.4 }, 6.2, -50, 280); ring({ 8, 8.4 }, 3.7); line({ { 8.4, 7.9 }, { 10.4, 5.6 } }); break;
    case Id::Drawbars: for (int k = 0; k < 4; ++k) { const double x = 2.6 + k * 3.6, y = std::initializer_list<double> { 11, 7.4, 9.4, 5 }.begin()[k]; line({ { x, 2 }, { x, y } }); p.drawRoundedRect(QRectF(x - 1.2, y, 2.4, 2.8), 0.7, 0.7); } break;
    case Id::Grains: { static const double g[][3] = { { 3, 9, 1.3 }, { 5.6, 5, 0.9 }, { 6.6, 11, 1.7 }, { 9, 7.4, 1.2 }, { 11, 3.6, 0.8 }, { 11.4, 10.6, 1.1 }, { 13.6, 7, 0.8 }, { 3.4, 4, 0.6 }, { 9.6, 13.4, 0.7 } }; for (const auto& x : g) ring({ x[0], x[1] }, x[2]); break; }
    case Id::Lyrics: line({ { 1.5, 3 }, { 9, 3 } }); line({ { 1.5, 6.5 }, { 7, 6.5 } }); line({ { 1.5, 10 }, { 5, 10 } }); p.drawRoundedRect(QRectF(P(9.8, 5.5), P(13.2, 11)), 1.7, 1.7); line({ { 11.5, 13 }, { 11.5, 14.8 } }); p.drawArc(QRectF(P(8, 6.5), P(15, 13.2)), 200 * 16, 140 * 16); break;
    case Id::Score: lighter(0.55, [&] { for (int k = 0; k < 4; ++k) line({ { 1.5, 4 + k * 2.7 }, { 14.5, 4 + k * 2.7 } }); }); p.save(); p.setPen(Qt::NoPen); p.setBrush(c); p.drawEllipse(P(6.5, 11), 2, 1.5); p.restore(); line({ { 8.4, 10.8 }, { 8.4, 2 } }); break;
    case Id::Saw: line({ { 1.5, 12 }, { 5.8, 4 }, { 5.8, 12 }, { 10.1, 4 }, { 10.1, 12 }, { 14.4, 4 }, { 14.4, 12 } }); break;
    default: return false;
    }
    return true;
}

} // namespace halfstar::Icons

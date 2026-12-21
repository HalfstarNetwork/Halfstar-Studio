#include "EffectGraphItem.h"
#include "Hints.h"
#include "core/App.h"
#include "ui/Theme.h"
#include "ui/widgets/Meter.h"

#include <QCursor>
#include <QMenu>
#include <QPainterPath>
#include <cmath>

namespace halfstar {

using dsp::EqBand;

static constexpr double kLow = 20, kHigh = 20000;       // Hz
static constexpr double kFloor = -60;                   // dB, dynamics
static constexpr double kReduction = 24;                // dB, from the top to the bottom of the history
static constexpr double kNear = 11, kLabels = 13;

EffectGraphItem::EffectGraphItem(QQuickItem* parent) : CrispItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setAcceptHoverEvents(true);
    setAntialiasing(true);
    connect(&UiClock::instance(), &UiClock::tick, this, &EffectGraphItem::tick);
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
    connect(&App::get(), &App::projectChanged, this, &EffectGraphItem::refresh);
}

QString EffectGraphItem::kindOf(int type) {
    if (type < 0) return {};
    switch (EffectGraph::of(EffectType(type)).kind) {
    case EffectGraph::Kind::Eq: return QStringLiteral("eq");
    case EffectGraph::Kind::Dynamics: return QStringLiteral("dynamics");
    case EffectGraph::Kind::Reduction: return QStringLiteral("reduction");
    default: return {};
    }
}

void EffectGraphItem::setEffectType(int type) {
    if (type == m_type) return;
    m_type = type;
    load();
}

void EffectGraphItem::setPrefix(const QString& prefix) {
    if (prefix == m_prefix) return;
    m_prefix = prefix;
    load();
}

void EffectGraphItem::load() {
    m_graph = m_type >= 0 ? &EffectGraph::of(EffectType(m_type)) : nullptr;
    m_infos = m_type >= 0 ? &effectParams(EffectType(m_type)) : nullptr;
    m_values.clear();
    m_reduction.fill(0.f);
    m_band = m_hover = m_drag = -1;
    m_range = 12;
    if (m_graph) for (const auto& b : m_graph->bands) if (b.gain >= 0) m_range = std::max(m_range, double((*m_infos)[size_t(b.gain)].max));
    refresh();
    // knobs to turn at once
    if (m_graph && m_graph->ownGroups())
        for (int i = 0; i < int(m_graph->bands.size()) && m_band < 0; ++i) if (!pointOf(i).isNull()) m_band = i;
    emit effectChanged();
    emit bandChanged();
}

std::array<int, 2> EffectGraphItem::ids() const { return { m_prefix.section('/', 1, 1).toInt(), m_prefix.section('/', 2, 2).toInt() }; }

void EffectGraphItem::refresh() {
    if (!m_infos || m_prefix.isEmpty()) return;
    std::vector<float> values;
    bool on = true;
    {
        auto& p = App::get().project();
        auto g = p.lock();
        const auto [track, uid] = ids();
        const EffectSlot* e = p.effect(track, uid);
        if (!e || int(e->type) != m_type) return;
        values = e->params;
        on = !e->bypass;
    }
    if (values.size() < m_infos->size()) return;
    if (values == m_values && on == m_on) return;
    const bool could = !m_values.empty() && canAdd();
    m_values = std::move(values);
    m_on = on;
    if (m_band >= 0 && m_graph->kind == EffectGraph::Kind::Eq && pointOf(m_band).isNull()) setBand(-1);
    if (could != canAdd()) emit bandsChanged();
    update();
}

void EffectGraphItem::tick() {
    if (!isVisible() || !m_graph || m_graph->kind == EffectGraph::Kind::None) return;
    refresh();      // automation, knobs
    if (m_graph->kind == EffectGraph::Kind::Eq) {
        if (++m_frame & 1) return;
        if (m_spectrum.update(ids()[0])) update();
        return;
    }
    const float now = m_on ? App::get().engine().effectReduction(ids()[1]) : 0.f;
    if (now < 0.02f && m_still) return;
    m_reduction[size_t(m_at)] = now;
    m_at = (m_at + 1) % HISTORY;
    m_still = std::all_of(m_reduction.begin(), m_reduction.end(), [](float v) { return v < 0.02f; });
    update();
}

void EffectGraphItem::setBand(int band) {
    if (band == m_band) return;
    m_band = band;
    update();
    emit bandChanged();
}

QStringList EffectGraphItem::hiddenGroups() const {
    QStringList out;
    if (m_graph && m_graph->ownGroups())
        for (int i = 0; i < int(m_graph->bands.size()); ++i) if (i != m_band) out << m_graph->bands[size_t(i)].group;
    return out;
}

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------
QRectF EffectGraphItem::curveArea() const {
    if (!m_graph || m_graph->kind != EffectGraph::Kind::Dynamics) return QRectF(0, 0, width(), height() - kLabels);
    const double side = std::min(height(), width() * 0.5);
    return QRectF(0, 0, side, height());
}
double EffectGraphItem::xOf(double hz) const { return std::log(hz / kLow) / std::log(kHigh / kLow) * width(); }
double EffectGraphItem::hzAt(double x) const { return kLow * std::pow(kHigh / kLow, std::clamp(x / std::max(1.0, width()), 0.0, 1.0)); }
double EffectGraphItem::yOf(double db) const { const QRectF r = curveArea(); return r.center().y() - db / (m_range * 1.12) * r.height() / 2; }
double EffectGraphItem::dbAt(double y) const { const QRectF r = curveArea(); return (r.center().y() - y) * 2 / r.height() * m_range * 1.12; }

QPointF EffectGraphItem::pointOf(int band) const {
    if (!m_graph || !m_infos || m_values.empty() || band < 0) return {};
    const QRectF r = curveArea();
    if (m_graph->kind == EffectGraph::Kind::Dynamics) {
        const double in = band == Threshold ? double(m_values[size_t(m_graph->threshold)]) : 0.0;
        if (band > Ratio) return {};
        // where the two straight lines meet, and the end of the second one
        EffectGraph straight = *m_graph;
        straight.knee = 0;
        const double out = std::clamp(straight.outputLevel(in, m_values), kFloor, 0.0);
        return QPointF(r.left() + (in - kFloor) / -kFloor * r.width(), r.bottom() - (out - kFloor) / -kFloor * r.height());
    }
    if (m_graph->kind != EffectGraph::Kind::Eq || band >= int(m_graph->bands.size())) return {};
    const auto& b = m_graph->bands[size_t(band)];
    const auto shape = m_graph->shapeOf(b, *m_infos, m_values);
    if (shape == EqBand::Off && b.shape >= 0) return {};
    return QPointF(xOf(m_values[size_t(b.freq)]), yOf(b.gain >= 0 && EqBand::hasGain(shape) ? m_values[size_t(b.gain)] : 0.f));
}

int EffectGraphItem::pointAt(const QPointF& pos) const {
    const int count = !m_graph ? 0 : m_graph->kind == EffectGraph::Kind::Dynamics ? 2 : int(m_graph->bands.size());
    int best = -1;
    double nearest = kNear * kNear;
    for (int i = 0; i < count; ++i) {
        const QPointF at = pointOf(i);
        if (at.isNull()) continue;
        // a point at the edge of the graph is only half visible: it can still be taken
        const QPointF d = pos - at;
        const double far = QPointF::dotProduct(d, d) - (i == m_band ? 1 : 0);     // of two together, the selected one
        if (far < nearest) { nearest = far; best = i; }
    }
    return best;
}

// ---------------------------------------------------------------------------
// Edits
// ---------------------------------------------------------------------------
void EffectGraphItem::set(int param, float value) {
    if (param < 0) return;
    const ParamInfo& info = (*m_infos)[size_t(param)];
    value = std::clamp(value, info.min, info.max);
    {
        auto& p = App::get().project();
        auto g = p.lock();
        const auto [track, uid] = ids();
        EffectSlot* e = p.effect(track, uid);
        if (!e || size_t(param) >= e->params.size()) return;
        e->params[size_t(param)] = value;
    }
    if (size_t(param) < m_values.size()) m_values[size_t(param)] = value;
    update();
}

static int choiceOf(const ParamInfo& info, const QString& name) { return std::max(0, int(info.choices.indexOf(name))); }

int EffectGraphItem::freeBand() const {
    if (!m_graph || !m_graph->ownGroups() || m_values.empty()) return -1;
    for (int i = 0; i < int(m_graph->bands.size()); ++i) if (pointOf(i).isNull()) return i;
    return -1;
}

void EffectGraphItem::addBandAt(double hz, double db) {
    const int i = freeBand();
    if (i < 0) return;
    const auto& b = m_graph->bands[size_t(i)];
    const QString shape = hz < 60 ? QStringLiteral("Low shelf") : hz > 12000 ? QStringLiteral("High shelf") : QStringLiteral("Bell");
    set(b.shape, float(choiceOf((*m_infos)[size_t(b.shape)], shape)));
    set(b.freq, float(hz));
    set(b.gain, float(db));
    if (b.q >= 0) set(b.q, (*m_infos)[size_t(b.q)].def);
    setBand(i);
    emit bandsChanged();
    App::get().commit(QStringLiteral("Add EQ band"));
    emit App::get().projectChanged();
}

void EffectGraphItem::removeBand(int band) {
    const auto& b = m_graph->bands[size_t(band)];
    if (b.shape < 0) return;
    set(b.shape, float(choiceOf((*m_infos)[size_t(b.shape)], QStringLiteral("Off"))));
    if (band == m_band) setBand(-1);
    m_hover = -1;
    emit bandsChanged();
    App::get().commit(QStringLiteral("Remove EQ band"));
    emit App::get().projectChanged();
}

void EffectGraphItem::drag(const QPointF& mouse, Qt::KeyboardModifiers mods) {
    const QPointF pos = mouse + m_grab;
    if (m_graph->kind == EffectGraph::Kind::Dynamics) {
        const QRectF r = curveArea();
        const double makeup = m_graph->makeup >= 0 ? double(m_values[size_t(m_graph->makeup)]) : 0.0;
        if (m_drag == Threshold) {
            set(m_graph->threshold, float(kFloor + (pos.x() - r.left()) / r.width() * -kFloor));
        } else {
            const double threshold = double(m_values[size_t(m_graph->threshold)]);
            const double out = kFloor + (r.bottom() - pos.y()) / r.height() * -kFloor - makeup;
            if (threshold < -0.5) set(m_graph->ratio, float(-threshold / std::max(0.01, out - threshold)));
        }
        return;
    }
    const auto& b = m_graph->bands[size_t(m_drag)];
    if (!(mods & Qt::ShiftModifier)) set(b.freq, float(hzAt(pos.x())));
    if (b.gain >= 0 && EqBand::hasGain(m_graph->shapeOf(b, *m_infos, m_values))) {
        const double db = dbAt(pos.y());
        set(b.gain, std::abs(db) < m_range * 0.015 ? 0.f : float(db));     // sticks to 0 dB
    }
}

void EffectGraphItem::mousePressEvent(QMouseEvent* e) {
    Hints::instance()->leave(this);
    refresh();
    const int at = pointAt(e->position());
    if (e->button() == Qt::RightButton) {
        if (at >= 0) showMenu(at);
        return;
    }
    m_drag = at;
    m_moved = false;
    if (at < 0) return;
    m_grab = pointOf(at) - e->position();
    setBand(at);
    update();
}

void EffectGraphItem::mouseMoveEvent(QMouseEvent* e) {
    if (m_drag < 0) return;
    m_moved = true;
    drag(e->position(), e->modifiers());
}

void EffectGraphItem::mouseReleaseEvent(QMouseEvent*) {
    if (m_drag < 0) return;
    const bool dynamics = m_graph->kind == EffectGraph::Kind::Dynamics;
    const QString what = dynamics ? (m_drag == Threshold ? QStringLiteral("Adjust Threshold") : QStringLiteral("Adjust Ratio")) : QStringLiteral("Move EQ band");
    m_drag = -1;
    if (m_moved) App::get().commit(what);
    m_moved = false;
    update();
}

void EffectGraphItem::mouseDoubleClickEvent(QMouseEvent* e) {
    if (!m_graph || e->button() != Qt::LeftButton) return;
    m_drag = -1;
    const int at = pointAt(e->position());
    if (m_graph->kind == EffectGraph::Kind::Dynamics) {
        if (at < 0) return;
        const int param = at == Threshold ? m_graph->threshold : m_graph->ratio;
        set(param, (*m_infos)[size_t(param)].def);
        App::get().commit(QStringLiteral("Reset %1").arg((*m_infos)[size_t(param)].name));
    } else if (at >= 0) {
        const auto& b = m_graph->bands[size_t(at)];
        // back to flat: no gain, and a cut goes back to its end
        if (b.gain >= 0) set(b.gain, 0.f);
        else set(b.freq, (*m_infos)[size_t(b.freq)].def);
        App::get().commit(QStringLiteral("Reset EQ band"));
    } else if (curveArea().contains(e->position())) {
        addBandAt(hzAt(e->position().x()), dbAt(e->position().y()));
    }
}

void EffectGraphItem::wheelEvent(QWheelEvent* e) {
    const int at = m_graph && m_graph->kind == EffectGraph::Kind::Eq ? pointAt(e->position()) : -1;
    const int q = at >= 0 ? m_graph->bands[size_t(at)].q : -1;
    if (q < 0 || !e->angleDelta().y()) { e->ignore(); return; }
    set(q, m_values[size_t(q)] * float(std::pow(1.15, e->angleDelta().y() / 120.0)));
    App::get().commit(QStringLiteral("Adjust %1").arg((*m_infos)[size_t(q)].name));
    e->accept();
}

void EffectGraphItem::showMenu(int band) {
    QMenu m;
    auto automate = [&](int param) {
        if (param < 0) return;
        const QString id = m_prefix + QString::number(param);
        m.addAction(QStringLiteral("Automate %1").arg((*m_infos)[size_t(param)].name.toLower()), [id] { App::get().createAutomation(id); });
    };
    if (m_graph->kind == EffectGraph::Kind::Dynamics) {
        automate(band == Threshold ? m_graph->threshold : m_graph->ratio);
        m.exec(QCursor::pos());
        return;
    }
    setBand(band);
    const auto& b = m_graph->bands[size_t(band)];
    if (b.shape >= 0) {
        const ParamInfo& shapes = (*m_infos)[size_t(b.shape)];
        for (int i = 0; i < shapes.choices.size(); ++i) {
            if (shapes.choices[i] == QStringLiteral("Off")) continue;
            QAction* a = m.addAction(shapes.choices[i], [this, param = b.shape, i] {
                set(param, float(i));
                App::get().commit(QStringLiteral("Change EQ band"));
                emit App::get().projectChanged();
            });
            a->setCheckable(true);
            a->setChecked(i == int(m_values[size_t(b.shape)]));
        }
        m.addSeparator();
    }
    automate(b.freq);
    automate(b.gain);
    automate(b.q);
    if (b.shape >= 0) {
        m.addSeparator();
        m.addAction(QStringLiteral("Remove band"), [this, band] { removeBand(band); });
    }
    m.exec(QCursor::pos());
}

QString EffectGraphItem::describe(int band) const {
    const auto text = [&](int param) { return (*m_infos)[size_t(param)].format(m_values[size_t(param)]); };
    if (m_graph->kind == EffectGraph::Kind::Dynamics)
        return band == Threshold ? QStringLiteral("Threshold : %1").arg(text(m_graph->threshold)) : QStringLiteral("Ratio : %1").arg(text(m_graph->ratio));
    const auto& b = m_graph->bands[size_t(band)];
    const auto shape = m_graph->shapeOf(b, *m_infos, m_values);
    if (shape == EqBand::Off) return QStringLiteral("Off");
    return EqBand::hasGain(shape) && b.gain >= 0 ? text(b.freq) + QStringLiteral("  ") + text(b.gain) : text(b.freq);
}

void EffectGraphItem::hoverMoveEvent(QHoverEvent* e) {
    if (!m_graph || !m_infos || m_values.empty()) return;
    const QPointF pos = e->position();
    const int at = pointAt(pos);
    if (at != m_hover) { m_hover = at; update(); }
    setCursor(at >= 0 ? (m_graph->kind != EffectGraph::Kind::Dynamics ? Qt::SizeAllCursor : at == Threshold ? Qt::SizeHorCursor : Qt::SizeVerCursor) : Qt::ArrowCursor);
    QString hint;
    QRectF part = QRectF(0, 0, width(), height());
    if (m_graph->kind == EffectGraph::Kind::Eq) {
        if (at >= 0) hint = m_graph->bands[size_t(at)].q >= 0 ? QStringLiteral("EQ band\nDrag it: left or right for the frequency, up or down for the volume. Wheel: wider or narrower. Double-click: flat. Right-click: more")
                                                                 : QStringLiteral("EQ band\nDrag it: left or right for the frequency, up or down for the volume. Double-click: flat. Right-click: automate");
        else hint = canAdd() ? QStringLiteral("Equalizer\nLow notes on the left, high ones on the right. Up makes them louder, down quieter. Double-click to add a band")
                             : QStringLiteral("Equalizer\nLow notes on the left, high ones on the right. Drag a point up to make them louder, down to make them quieter");
    } else if (at >= 0) {
        hint = at == Threshold ? QStringLiteral("Threshold\nDrag it left: quieter sounds are held back too") : QStringLiteral("Ratio\nDrag it down: loud sounds are held back harder");
    } else {
        hint = m_graph->kind == EffectGraph::Kind::Dynamics && curveArea().contains(pos)
            ? QStringLiteral("Curve\nLevel that comes in from left to right, level that goes out from bottom to top")
            : QStringLiteral("Gain reduction\nHow much the sound is turned down, as it happens. A few decibels are enough most of the time");
    }
    if (at >= 0) { const QPointF c = pointOf(at); part = QRectF(c.x() - kNear, c.y() - kNear, 2 * kNear, 2 * kNear); }
    Hints::instance()->hover(this, hint, part);
}

void EffectGraphItem::hoverLeaveEvent(QHoverEvent*) {
    Hints::instance()->leave(this);
    if (m_hover >= 0) { m_hover = -1; update(); }
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------
static QColor withAlpha(QColor c, int alpha) { c.setAlpha(alpha); return c; }

void EffectGraphItem::paint(QPainter* pp) {
    QPainter& p = *pp;
    crisp::fill(p, QRectF(0, 0, width(), height()), Theme::c().field);
    if (!m_graph || m_values.empty()) return;
    switch (m_graph->kind) {
    case EffectGraph::Kind::Eq: paintEq(p); break;
    case EffectGraph::Kind::Dynamics: {
        const QRectF r = curveArea();
        paintReduction(p, QRectF(r.right(), 0, width() - r.right(), height()));
        paintCurve(p, r);
        break;
    }
    case EffectGraph::Kind::Reduction: paintReduction(p, QRectF(0, 0, width(), height())); break;
    default: break;
    }
}

void EffectGraphItem::paintEq(QPainter& p) {
    const auto& t = Theme::c();
    const double w = width();
    const QRectF r = curveArea();
    p.setFont(Theme::uiFont(7));
    for (const auto& [f, label] : { std::pair(50.0, "50"), std::pair(100.0, "100"), std::pair(200.0, "200"), std::pair(500.0, "500"), std::pair(1000.0, "1k"),
                                    std::pair(2000.0, "2k"), std::pair(5000.0, "5k"), std::pair(10000.0, "10k") }) {
        crisp::vline(p, xOf(f), 0, r.bottom(), t.gridMinor);
        p.setPen(t.textDim);
        p.drawText(QRectF(xOf(f) - 16, r.bottom() + 1, 32, 11), Qt::AlignCenter, QString::fromLatin1(label));
    }
    const int step = m_range > 18 ? 12 : 6;
    for (int db = -int(m_range) / step * step; db <= int(m_range); db += step) {
        crisp::hline(p, yOf(db), 0, w, db ? t.gridMinor : t.gridMajor);
        if (!db) continue;
        p.setPen(t.textDim);
        p.drawText(QRectF(3, yOf(db) - 6, 24, 12), Qt::AlignVCenter | Qt::AlignLeft, (db > 0 ? QStringLiteral("+") : QString()) + QString::number(db));
    }

    p.save();
    p.setClipRect(r);
    // What is heard
    QPainterPath sound(QPointF(xOf(SpectrumAnalyser::frequency(0)), r.bottom()));
    const auto& level = m_spectrum.level();
    for (int b = 0; b < SpectrumAnalyser::BANDS; ++b) sound.lineTo(xOf(SpectrumAnalyser::frequency(b + 0.5)), r.bottom() - level[size_t(b)] * (r.height() - 4));
    sound.lineTo(w, r.bottom());
    sound.closeSubpath();
    p.fillPath(sound, withAlpha(t.textDim, 60));

    // Each band, then all of them together
    const float sr = App::get().engine().sampleRate();
    const int points = std::max(2, int(w / 2));
    std::vector<double> total(size_t(points + 1), 0.0);
    const QColor color = m_on ? t.accent : t.textDim;
    for (int i = 0; i < int(m_graph->bands.size()); ++i) {
        const EqBand eq = m_graph->filterOf(m_graph->bands[size_t(i)], *m_infos, m_values, sr);
        if (!eq.count) continue;
        QPainterPath own(QPointF(0, yOf(0)));
        for (int k = 0; k <= points; ++k) {
            const double x = w * k / points, db = eq.response(hzAt(x), sr);
            total[size_t(k)] += db;
            own.lineTo(x, yOf(std::max(db, -3 * m_range)));
        }
        own.lineTo(w, yOf(0));
        if (i == m_band || i == m_hover) p.fillPath(own, withAlpha(color, 45));
    }
    QPainterPath curve;
    for (int k = 0; k <= points; ++k) {
        const QPointF at(w * k / points, yOf(std::max(total[size_t(k)], -3 * m_range)));
        if (k) curve.lineTo(at); else curve.moveTo(at);
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(color, 2));
    p.drawPath(curve);
    for (int i = 0; i < int(m_graph->bands.size()); ++i) paintPoint(p, i, color);
    p.restore();
}

void EffectGraphItem::paintPoint(QPainter& p, int band, const QColor& color) {
    const auto& t = Theme::c();
    const QPointF at = pointOf(band);
    if (at.isNull()) return;
    const bool strong = band == m_band || band == m_hover;
    const double size = strong ? 8 : 6.5;
    const bool idle = m_graph->kind == EffectGraph::Kind::Eq && m_graph->shapeOf(m_graph->bands[size_t(band)], *m_infos, m_values) == EqBand::Off;
    p.setPen(QPen(idle ? t.textDim : color, 1.6));
    p.setBrush(band == m_band && !idle ? color : t.panel);
    p.drawEllipse(at, size, size);
    if (m_graph->kind == EffectGraph::Kind::Eq) {
        p.setFont(Theme::uiFont(7, QFont::DemiBold));
        p.setPen(band == m_band && !idle ? Theme::inkOn(color) : t.text);
        p.drawText(QRectF(at.x() - 8, at.y() - 8, 16, 16), Qt::AlignCenter, QString::number(band + 1));
    }
    if (band != m_hover && band != m_drag) return;
    const QString text = describe(band);
    p.setFont(Theme::uiFont(8, QFont::Medium));
    const double tw = QFontMetricsF(p.font()).horizontalAdvance(text) + 12;
    const QRectF r = curveArea();
    QRectF box(std::clamp(at.x() - tw / 2, r.left() + 2, std::max(r.left() + 2, r.right() - tw - 2)), at.y() - 29, tw, 17);
    if (box.top() < 2) box.moveTop(at.y() + 13);
    p.setPen(Qt::NoPen);
    p.setBrush(t.menu);
    p.drawRoundedRect(box, 4, 4);
    p.setPen(t.text);
    p.drawText(box, Qt::AlignCenter, text);
}

void EffectGraphItem::paintCurve(QPainter& p, const QRectF& r) {
    const auto& t = Theme::c();
    const auto at = [&](double in, double out) {
        return QPointF(r.left() + (in - kFloor) / -kFloor * r.width(), r.bottom() - (std::min(out, 0.0) - kFloor) / -kFloor * r.height());
    };
    crisp::fill(p, r, t.field);
    for (int db = -48; db < 0; db += 12) {
        crisp::vline(p, at(db, 0).x(), r.top(), r.bottom(), t.gridMinor);
        crisp::hline(p, at(0, db).y(), r.left(), r.right(), t.gridMinor);
    }
    crisp::vline(p, r.right() - 1, r.top(), r.bottom(), t.border);
    p.setPen(QPen(t.gridMajor, 1, Qt::DashLine));
    p.drawLine(at(kFloor, kFloor), at(0, 0));
    const QColor color = m_on ? t.accent : t.textDim;
    QPainterPath curve(at(kFloor, m_graph->outputLevel(kFloor, m_values)));
    for (double in = kFloor + 1; in <= 0; in += 1) curve.lineTo(at(in, m_graph->outputLevel(in, m_values)));
    p.save();
    p.setClipRect(r);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(color, 2));
    p.drawPath(curve);
    p.restore();
    paintPoint(p, Ratio, color);
    paintPoint(p, Threshold, color);
}

void EffectGraphItem::paintReduction(QPainter& p, const QRectF& r) {
    const auto& t = Theme::c();
    p.setFont(Theme::uiFont(7));
    for (int db = 6; db < int(kReduction); db += 6) {
        const double y = r.top() + db / kReduction * r.height();
        crisp::hline(p, y, r.left(), r.right(), t.gridMinor);
        p.setPen(t.textDim);
        p.drawText(QRectF(r.left() + 13, y - 11, 30, 11), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("-%1").arg(db));
    }
    const QColor color = m_on ? t.accent : t.textDim;
    QPainterPath shape(r.topLeft());
    float most = 0;     // of the last second: a number that can be read
    for (int i = 0; i < HISTORY; ++i) {
        const float v = m_reduction[size_t((m_at + i) % HISTORY)];
        shape.lineTo(r.left() + r.width() * i / (HISTORY - 1), r.top() + std::min(1.0, v / kReduction) * r.height());
        if (i >= HISTORY - 30) most = std::max(most, v);
    }
    shape.lineTo(r.topRight());
    shape.closeSubpath();
    p.fillPath(shape, withAlpha(color, 90));
    p.setPen(most > 0.05f ? t.text : t.textDim);
    p.setFont(Theme::monoFont(8.5));
    p.drawText(r.adjusted(0, 0, -6, -5), Qt::AlignRight | Qt::AlignBottom, most > 0.05f ? QStringLiteral("-%1 dB").arg(double(most), 0, 'f', 1) : QStringLiteral("0 dB"));
}

} // namespace halfstar

#include "EffectGraphItem.h"
#include "ui/Cursors.h"
#include "Hints.h"
#include "audio/Sample.h"
#include "core/App.h"
#include "core/NativePlugins.h"
#include "ui/ParamMenu.h"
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
    connect(&m_probe, &EffectProbe::measured, this, [this] { update(); });
}

QString EffectGraphItem::kindOf(int type) {
    if (type < 0) return {};
    switch (EffectGraph::of(EffectType(type)).kind) {
    case EffectGraph::Kind::Eq: return QStringLiteral("eq");
    case EffectGraph::Kind::Dynamics: return QStringLiteral("dynamics");
    case EffectGraph::Kind::Reduction: return QStringLiteral("reduction");
    case EffectGraph::Kind::Filter: return QStringLiteral("filter");
    case EffectGraph::Kind::Bands: return QStringLiteral("bands");
    case EffectGraph::Kind::Decay: return QStringLiteral("decay");
    case EffectGraph::Kind::Tuner: return QStringLiteral("tuner");
    case EffectGraph::Kind::Shape: case EffectGraph::Kind::Echoes: case EffectGraph::Kind::Hit: case EffectGraph::Kind::Level: return QStringLiteral("measured");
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
    if (m_graph) for (const int gain : m_graph->gains) m_range = std::max(m_range, double((*m_infos)[size_t(gain)].max));
    if (m_graph && m_graph->kind == EffectGraph::Kind::Filter) m_range = 30;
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
    QString file;
    bool on = true;
    {
        auto& p = App::get().project();
        auto g = p.lock();
        const auto [track, uid] = ids();
        const EffectSlot* e = p.effect(track, uid);
        if (!e || int(e->type) != m_type) return;
        values = e->params;
        on = !e->bypass;
        file = e->file;
    }
    if (values.size() < m_infos->size()) return;
    if (values == m_values && on == m_on && file == m_file) return;
    const bool could = !m_values.empty() && canAdd();
    m_values = std::move(values);
    m_on = on;
    m_file = file;
    m_stale = true;
    if (m_band >= 0 && m_graph->kind == EffectGraph::Kind::Eq && pointOf(m_band).isNull()) setBand(-1);
    if (could != canAdd()) emit bandsChanged();
    update();
}

void EffectGraphItem::tick() {
    if (!isVisible() || !m_graph || m_graph->kind == EffectGraph::Kind::None) return;
    refresh();      // automation, knobs
    if (m_graph->kind == EffectGraph::Kind::Decay) return;
    if (m_graph->isMeasured()) { measure(); return; }
    if (m_graph->kind == EffectGraph::Kind::Tuner) {
        const float key = m_on ? App::get().engine().effectReduction(ids()[1]) / 0.375f : 0.f;
        if (key != m_key) { m_key = key; update(); }
        return;
    }
    if (overSpectrum()) {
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

// Asks for a new picture when something changed, a few times a second while a knob turns
void EffectGraphItem::measure() {
    auto& engine = App::get().engine();
    const double at = engine.shownTicks(), bpm = App::get().project().tempoAt(at);
    if (std::abs(bpm - m_bpm) > 0.01) { m_bpm = bpm; m_stale = true; }
    const double beat = m_graph->follows && engine.isPlaying() ? std::fmod(at / PPQ, m_graph->beats) : -1;
    const float less = m_graph->kind == EffectGraph::Kind::Shape && m_on ? engine.effectReduction(ids()[1]) : 0.f;
    if (std::abs(less - m_less) > 0.05f) { m_less = less; update(); }
    if (beat != m_beat) { m_beat = beat; update(); }
    if (++m_frame % 5 || !m_stale || m_probe.busy() || m_values.empty()) return;
    m_stale = false;
    using Test = EffectProbe::Test;
    EffectProbe::Request r;
    r.type = EffectType(m_type);
    r.values = m_values;
    r.test = m_graph->kind == EffectGraph::Kind::Shape ? Test::Shape : m_graph->kind == EffectGraph::Kind::Echoes ? Test::Echoes
           : m_graph->kind == EffectGraph::Kind::Hit ? Test::Hit : Test::Level;
    r.bpm = m_bpm;
    r.beats = m_graph->beats;
    if (!m_file.isEmpty()) r.sound = SampleCache::instance().get(m_file);
    m_probe.ask(r);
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

bool EffectGraphItem::overSpectrum() const {
    return m_graph && (m_graph->kind == EffectGraph::Kind::Eq || m_graph->kind == EffectGraph::Kind::Filter || m_graph->kind == EffectGraph::Kind::Bands);
}

int EffectGraphItem::pointCount() const {
    if (!m_graph) return 0;
    switch (m_graph->kind) {
    case EffectGraph::Kind::Dynamics: return 2;
    case EffectGraph::Kind::Filter: return 1;
    case EffectGraph::Kind::Bands: return int(m_graph->gains.size() + m_graph->splits.size());     // the gains, then the splits
    default: return int(m_graph->bands.size());
    }
}

std::array<int, 2> EffectGraphItem::paramsOf(int band) const {
    switch (m_graph->kind) {
    case EffectGraph::Kind::Dynamics:
        if (band == Threshold) return { m_graph->threshold, -1 };
        return { -1, m_graph->ratio };
    case EffectGraph::Kind::Filter: return { m_graph->frequency, m_graph->resonance };
    case EffectGraph::Kind::Bands: {
        const int gains = int(m_graph->gains.size());
        if (band < gains) return { -1, m_graph->gains[size_t(band)] };
        return { m_graph->splits[size_t(band - gains)], -1 };
    }
    default: return { m_graph->bands[size_t(band)].freq, m_graph->bands[size_t(band)].gain };
    }
}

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
    if (band >= pointCount()) return {};
    if (m_graph->kind == EffectGraph::Kind::Filter)
        return QPointF(xOf(m_values[size_t(m_graph->frequency)]), yOf(dsp::Svf::peakDb(m_values[size_t(m_graph->resonance)])));
    if (m_graph->kind == EffectGraph::Kind::Bands) {
        const auto [split, gain] = paramsOf(band);
        if (gain < 0) return QPointF(xOf(m_values[size_t(split)]), r.bottom() - 12);
        const double left = band ? xOf(m_values[size_t(m_graph->splits[size_t(band - 1)])]) : 0;
        const double right = band < int(m_graph->splits.size()) ? xOf(m_values[size_t(m_graph->splits[size_t(band)])]) : width();
        return QPointF((left + right) / 2, yOf(m_values[size_t(gain)]));
    }
    if (m_graph->kind != EffectGraph::Kind::Eq || band >= int(m_graph->bands.size())) return {};
    const auto& b = m_graph->bands[size_t(band)];
    const auto shape = m_graph->shapeOf(b, *m_infos, m_values);
    if (shape == EqBand::Off && b.shape >= 0) return {};
    return QPointF(xOf(m_values[size_t(b.freq)]), yOf(b.gain >= 0 && EqBand::hasGain(shape) ? m_values[size_t(b.gain)] : 0.f));
}

int EffectGraphItem::pointAt(const QPointF& pos) const {
    const int count = pointCount();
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
    if (m_graph->kind != EffectGraph::Kind::Eq) {
        const auto [across, up] = paramsOf(m_drag);
        const double db = dbAt(pos.y());
        if (across >= 0 && !(mods & Qt::ShiftModifier)) set(across, float(hzAt(pos.x())));
        if (m_graph->kind == EffectGraph::Kind::Filter) set(up, float(dsp::Svf::resonanceFor(db)));
        else if (up >= 0) set(up, std::abs(db) < m_range * 0.03 ? 0.f : float(db));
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
    Hints::instance()->putAway();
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
    const auto [across, up] = paramsOf(m_drag);
    const QString what = m_graph->kind == EffectGraph::Kind::Eq ? QStringLiteral("Move EQ band")
                                                                : QStringLiteral("Adjust %1").arg((*m_infos)[size_t(across >= 0 ? across : up)].name);
    m_drag = -1;
    if (m_moved) App::get().commit(what);
    m_moved = false;
    update();
}

void EffectGraphItem::mouseDoubleClickEvent(QMouseEvent* e) {
    if (!m_graph || e->button() != Qt::LeftButton) return;
    m_drag = -1;
    const int at = pointAt(e->position());
    if (m_graph->kind != EffectGraph::Kind::Eq) {
        if (at < 0) return;
        const auto [across, up] = paramsOf(at);
        for (const int param : { across, up }) if (param >= 0) set(param, (*m_infos)[size_t(param)].def);
        App::get().commit(QStringLiteral("Reset %1").arg((*m_infos)[size_t(across >= 0 ? across : up)].name));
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
        if (param >= 0) addParamActions(*m.addMenu(QStringLiteral("Move %1").arg((*m_infos)[size_t(param)].name.toLower())), m_prefix + QString::number(param));
    };
    if (m_graph->kind != EffectGraph::Kind::Eq) {
        for (const int param : paramsOf(band)) automate(param);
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
    if (m_graph->kind != EffectGraph::Kind::Eq) {
        QStringList parts;
        for (const int param : paramsOf(band)) if (param >= 0) parts << QStringLiteral("%1 : %2").arg((*m_infos)[size_t(param)].name, text(param));
        return parts.join(QStringLiteral("   "));
    }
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
    if (at < 0) setCursor(cursors::of(cursors::Kind::Arrow));
    else if (const auto [across, up] = paramsOf(at); across >= 0 && up >= 0) setCursor(cursors::of(cursors::Kind::Move));
    else setCursor(cursors::of(across >= 0 ? cursors::Kind::SizeH : cursors::Kind::SizeV));
    QString hint;
    QRectF part = QRectF(0, 0, width(), height());
    if (m_graph->kind == EffectGraph::Kind::Tuner) {
        hint = QStringLiteral("Tuner\nPlay one note. Too low: the mark is on the left. Too high: on the right. It turns green when the note is right");
    } else if (m_graph->kind == EffectGraph::Kind::Eq && m_graph->moves && at < 0) {
        hint = QStringLiteral("Dynamic EQ\nHow far each band goes when its frequencies are louder than its threshold. The rest of the time the sound is not changed");
    } else if (m_graph->kind == EffectGraph::Kind::Eq) {
        if (at >= 0) hint = m_graph->bands[size_t(at)].q >= 0 ? QStringLiteral("EQ band\nDrag it: left or right for the frequency, up or down for the volume. Wheel: wider or narrower. Double-click: flat. Right-click: more")
                                                                 : QStringLiteral("EQ band\nDrag it: left or right for the frequency, up or down for the volume. Double-click: flat. Right-click: automation, LFO, macros, MIDI");
        else hint = canAdd() ? QStringLiteral("Equalizer\nLow notes on the left, high ones on the right. Up makes them louder, down quieter. Double-click to add a band")
                             : QStringLiteral("Equalizer\nLow notes on the left, high ones on the right. Drag a point up to make them louder, down to make them quieter");
    } else if (m_graph->kind == EffectGraph::Kind::Filter) {
        hint = QStringLiteral("Filter\nDrag the point: left or right for the frequency, up for more resonance. Double-click: back to normal. Right-click: automation, LFO, macros, MIDI");
    } else if (m_graph->kind == EffectGraph::Kind::Bands) {
        hint = at < 0 ? QStringLiteral("Bands\nThe bass, the middle and the treble are treated apart. Drag the numbers for their volume, the lines for where they meet")
             : paramsOf(at)[0] >= 0 ? QStringLiteral("Split\nDrag it left or right: where one band ends and the next one begins")
                                    : QStringLiteral("Band\nDrag it up or down: louder or quieter. Double-click: back to normal");
    } else if (m_graph->kind == EffectGraph::Kind::Decay) {
        hint = QStringLiteral("How the sound dies\nWhat comes back after a clap, from left to right: first the walls one by one, then all of them together");
    } else if (m_graph->kind == EffectGraph::Kind::Shape) {
        hint = QStringLiteral("What it does to a wave\nIn grey, a pure and loud note before the effect. In colour, the same note after it. The more its shape changes, the more harmonics are added");
    } else if (m_graph->kind == EffectGraph::Kind::Echoes) {
        hint = QStringLiteral("What comes back after a click\nThe left side is above the line, the right side under it. The lines are the beats of the song");
    } else if (m_graph->kind == EffectGraph::Kind::Hit) {
        hint = QStringLiteral("What it does to a drum\nIn grey, a hit before the effect. In colour, the same hit after it");
    } else if (m_graph->kind == EffectGraph::Kind::Level) {
        hint = QStringLiteral("What it does to the volume\nA held note, beat after beat. When the two sides are not the same, the second colour is the right one");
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
    case EffectGraph::Kind::Filter: paintFilter(p); break;
    case EffectGraph::Kind::Bands: paintBands(p); break;
    case EffectGraph::Kind::Dynamics: {
        const QRectF r = curveArea();
        paintReduction(p, QRectF(r.right(), 0, width() - r.right(), height()));
        paintCurve(p, r);
        break;
    }
    case EffectGraph::Kind::Reduction: paintReduction(p, QRectF(0, 0, width(), height())); break;
    case EffectGraph::Kind::Decay: paintDecay(p); break;
    case EffectGraph::Kind::Tuner: paintTuner(p); break;
    case EffectGraph::Kind::Shape: case EffectGraph::Kind::Echoes: case EffectGraph::Kind::Hit: case EffectGraph::Kind::Level: paintMeasured(p); break;
    default: break;
    }
}

// The scales, and what is heard behind the curve
void EffectGraphItem::paintSpectrum(QPainter& p) {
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
    QPainterPath sound(QPointF(xOf(SpectrumAnalyser::frequency(0)), r.bottom()));
    const auto& level = m_spectrum.level();
    for (int b = 0; b < SpectrumAnalyser::BANDS; ++b) sound.lineTo(xOf(SpectrumAnalyser::frequency(b + 0.5)), r.bottom() - level[size_t(b)] * (r.height() - 4));
    sound.lineTo(w, r.bottom());
    sound.closeSubpath();
    p.fillPath(sound, withAlpha(t.textDim, 60));
    p.restore();
}

void EffectGraphItem::paintFilter(QPainter& p) {
    paintSpectrum(p);
    const QColor color = m_on ? Theme::c().accent : Theme::c().textDim;
    const float sr = App::get().engine().sampleRate();
    dsp::Svf filter;
    filter.set(sr, m_values[size_t(m_graph->frequency)], m_values[size_t(m_graph->resonance)]);
    const double mix = m_graph->mix >= 0 ? double(m_values[size_t(m_graph->mix)]) : 1.0;
    QPainterPath curve;
    for (int x = 0; x <= int(width()) + 1; x += 2) {
        const QPointF at(x, yOf(std::max(filter.response(hzAt(x), sr, int(m_values[size_t(m_graph->type)]), mix), -3 * m_range)));
        if (x) curve.lineTo(at); else curve.moveTo(at);
    }
    p.save();
    p.setClipRect(curveArea());
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(color, 2));
    p.drawPath(curve);
    paintPoint(p, 0, color);
    p.restore();
}

void EffectGraphItem::paintBands(QPainter& p) {
    paintSpectrum(p);
    const auto& t = Theme::c();
    const QColor color = m_on ? t.accent : t.textDim;
    const QRectF r = curveArea();
    const int gains = int(m_graph->gains.size());
    p.save();
    p.setClipRect(r);
    for (int i = 0; i < gains; ++i) {
        const int split = gains + i - 1;    // on the left of this band
        const double left = i ? pointOf(split).x() : 0, right = i + 1 < gains ? pointOf(split + 1).x() : width(), y = pointOf(i).y();
        crisp::fill(p, QRectF(QPointF(left, std::min(y, yOf(0))), QPointF(right, std::max(y, yOf(0)))), withAlpha(color, 45));
        crisp::hline(p, y - 1, left, right, color, 2);
        if (i) crisp::vline(p, left, 0, r.bottom(), split == m_hover || split == m_drag ? color : t.textDim);
    }
    for (int i = pointCount() - 1; i >= 0; --i) paintPoint(p, i, color);
    p.restore();
}

void EffectGraphItem::paintEq(QPainter& p) {
    paintSpectrum(p);
    const auto& t = Theme::c();
    const double w = width();
    p.save();
    p.setClipRect(curveArea());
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
    QPointF at = pointOf(band);
    if (at.isNull()) return;
    const bool strong = band == m_band || band == m_hover;
    const double size = strong ? 8 : 6.5;
    at.setX(std::clamp(at.x(), size + 1, std::max(size + 1, width() - size - 1)));     // whole at the ends of the scale too
    const bool idle = m_graph->kind == EffectGraph::Kind::Eq && m_graph->shapeOf(m_graph->bands[size_t(band)], *m_infos, m_values) == EqBand::Off;
    p.setPen(QPen(idle ? t.textDim : color, 1.6));
    p.setBrush(band == m_band && !idle ? color : t.panel);
    p.drawEllipse(at, size, size);
    if (m_graph->kind == EffectGraph::Kind::Eq || (m_graph->kind == EffectGraph::Kind::Bands && band < int(m_graph->gains.size()))) {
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

void EffectGraphItem::paintTuner(QPainter& p) {
    const auto& t = Theme::c();
    const bool heard = m_key > 0;
    const int key = int(std::lround(m_key));
    const double cents = heard ? 100.0 * double(m_key - float(key)) : 0, middle = width() / 2, wide = width() / 2 - 24, y = height() - 30;
    const bool right = heard && std::abs(cents) < 3;
    const QColor good(0x3f, 0xb9, 0x6b), color = !heard ? t.textDim : right ? good : t.accent;
    for (int c = -50; c <= 50; c += 10) {
        const double x = middle + wide * c / 50.0, h = c == 0 ? 20 : c % 50 == 0 ? 14 : 8;
        crisp::fill(p, QRectF(x - (c == 0 ? 1 : 0.5), y - h / 2, c == 0 ? 2 : 1, h), c == 0 ? (right ? good : t.text) : t.textDim);
    }
    p.setPen(t.textDim);
    p.setFont(Theme::uiFont(7));
    p.drawText(QRectF(middle - wide - 20, y + 9, 40, 14), Qt::AlignCenter, QStringLiteral("-50"));
    p.drawText(QRectF(middle + wide - 20, y + 9, 40, 14), Qt::AlignCenter, QStringLiteral("+50"));
    p.setPen(color);
    p.setFont(Theme::uiFont(26, QFont::DemiBold));
    p.drawText(QRectF(0, 6, width(), y - 18), Qt::AlignCenter, heard ? noteName(key) : QStringLiteral("–"));
    p.setFont(Theme::monoFont(8.5));
    if (!heard) { p.drawText(QRectF(0, y + 8, width(), 16), Qt::AlignCenter, QStringLiteral("Play one note")); return; }
    crisp::fill(p, QRectF(middle + wide * cents / 50.0 - 2, y - 12, 4, 24), color);
    p.drawText(QRectF(0, y + 8, width(), 16), Qt::AlignCenter, right ? QStringLiteral("In tune") : QStringLiteral("%1%2 cents").arg(cents > 0 ? QStringLiteral("+") : QString()).arg(int(std::lround(cents))));
    // As a frequency, for synths and filters
    const double a = m_graph->reference >= 0 ? double(m_values[size_t(m_graph->reference)]) : 440;
    p.setPen(t.textDim);
    p.drawText(QRectF(0, 6, width() - 8, 16), Qt::AlignRight, QStringLiteral("%1 Hz").arg(a * std::exp2((double(m_key) - 69) / 12), 0, 'f', 1));
}

void EffectGraphItem::paintDecay(QPainter& p) {
    const auto& t = Theme::c();
    const QString feature = nativeProvides(EffectType(m_type));
    std::vector<float> level(size_t(std::max(2, int(width() / 2)))), length(1);
    const SamplePtr sound = m_file.isEmpty() ? nullptr : SampleCache::instance().get(m_file);
    if (!native::picture(feature, 0, m_values, level, sound.get()) || !native::picture(feature, 1, m_values, length, sound.get())) return;
    const QRectF r(0, 0, width(), height() - kLabels);
    const double late = m_graph->delay >= 0 ? double(m_values[size_t(m_graph->delay)]) / 1000 : 0, seconds = std::max(0.05, double(length[0]) * 10 + late);
    // Seconds
    double step = 0.05;
    for (const double next : { 0.1, 0.2, 0.5, 1.0, 2.0 }) if (seconds / step > 8) step = next;
    p.setFont(Theme::uiFont(7));
    for (double at = step; at < seconds; at += step) {
        const double x = r.width() * at / seconds;
        crisp::vline(p, x, 0, r.bottom(), t.gridMinor);
        p.setPen(t.textDim);
        p.drawText(QRectF(x - 30, r.bottom(), 60, kLabels), Qt::AlignCenter, step < 1 && seconds < 1 ? QStringLiteral("%1 ms").arg(int(std::lround(at * 1000))) : QStringLiteral("%1 s").arg(at, 0, 'g', 3));
    }
    const QColor color = m_on ? t.accent : t.textDim;
    const double begin = r.width() * late / seconds, wide = r.width() - begin;
    QPainterPath line;
    for (size_t i = 0; i < level.size(); ++i) {
        const QPointF at(begin + wide * double(i) / double(level.size() - 1), r.bottom() - std::clamp(double(level[i]), 0.0, 1.0) * (r.height() - 8));
        if (i) line.lineTo(at); else line.moveTo(at);
    }
    QPainterPath area = line;
    area.lineTo(r.right(), r.bottom());
    area.lineTo(begin, r.bottom());
    area.closeSubpath();
    p.fillPath(area, withAlpha(color, 70));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(color, 1.5));
    p.drawPath(line);
}

void EffectGraphItem::paintMeasured(QPainter& p) {
    const auto& t = Theme::c();
    const auto& picture = m_probe.picture();
    if (picture.left.size() < 2 || picture.seconds <= 0) return;
    const auto kind = m_graph->kind;
    const bool wave = kind == EffectGraph::Kind::Shape, echoes = kind == EffectGraph::Kind::Echoes, level = kind == EffectGraph::Kind::Level;
    const QRectF r(0, 0, width(), height() - (wave ? 0 : kLabels));
    const QColor color = m_on ? t.accent : t.textDim, second = m_on ? t.accent2 : t.textDim;

    // What passes: beats, or milliseconds when all is over before the first of them
    if (!wave) {
        const double beat = 60 / std::max(1.0, m_bpm), beats = picture.seconds / beat;
        const bool inBeats = beats > 0.9 && kind != EffectGraph::Kind::Hit;
        double step = inBeats ? 1 : 0.01;
        if (inBeats) while (beats / step > 16) step *= 2;
        else for (const double next : { 0.02, 0.05, 0.1, 0.2, 0.5 }) if (picture.seconds / step > 8) step = next;
        p.setFont(Theme::uiFont(7));
        for (int i = 1; i * step * (inBeats ? beat : 1) < picture.seconds * 0.999; ++i) {
            const double x = r.width() * i * step * (inBeats ? beat : 1) / picture.seconds;
            crisp::vline(p, x, 0, r.bottom(), inBeats && int(i * step) % 4 == 0 ? t.gridMajor : t.gridMinor);
            p.setPen(t.textDim);
            p.drawText(QRectF(x - 30, r.bottom(), 60, kLabels), Qt::AlignCenter, inBeats ? QStringLiteral("%1").arg(int(i * step) + (level ? 1 : 0))
                                                                                          : QStringLiteral("%1 ms").arg(int(std::lround(i * step * 1000))));
        }
    }

    double top = 1;
    for (const auto* side : { &picture.left, &picture.right }) for (const float v : *side) if (!echoes) top = std::max(top, std::abs(double(v)));
    top = std::min(top, 4.0) * 1.08;
    const auto yFor = [&](double v, int side) {
        if (wave) return r.center().y() - v / top * r.height() / 2;
        if (!echoes) return r.bottom() - std::min(v, top) / top * r.height();
        const double tall = v > 0.002 ? std::min(1.0, 1 + 20 * std::log10(v) / 54) : 0;     // as it is heard: 54 dB
        return r.center().y() - side * tall * (r.height() / 2 - 2);
    };
    // One point for each pixel at most: the loudest of what it covers
    const auto line = [&](const std::vector<float>& of, int side) {
        QPainterPath path;
        const size_t n = of.size();
        const int points = int(std::min<double>(double(n - 1), std::max(2.0, r.width())));
        for (int k = 0; k <= points; ++k) {
            const size_t from = size_t(double(k) * double(n - 1) / points);
            float v = of[from];
            if (!wave) for (size_t i = from + 1; i < std::min(n, size_t(double(k + 1) * double(n - 1) / points)); ++i) v = std::max(v, of[i]);
            const QPointF at(r.width() * k / points, yFor(double(v), side));
            if (k) path.lineTo(at); else path.moveTo(at);
        }
        return path;
    };
    const auto draw = [&](const QPainterPath& path, const QColor& c, double base, int fill) {
        if (fill) {
            QPainterPath area = path;
            area.lineTo(r.right(), base);
            area.lineTo(r.left(), base);
            area.closeSubpath();
            p.fillPath(area, withAlpha(c, fill));
        }
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(c, 1.6));
        p.drawPath(path);
    };
    p.save();
    p.setClipRect(r);
    if (wave || echoes) crisp::hline(p, r.center().y(), 0, r.width(), t.gridMajor);
    if (level) crisp::hline(p, yFor(1, 1), 0, r.width(), t.gridMajor);
    if (!picture.before.empty()) draw(line(picture.before, 1), t.textDim, r.bottom(), wave ? 0 : 40);
    if (echoes) {
        draw(line(picture.left, 1), color, r.center().y(), 70);
        draw(line(picture.right, -1), color, r.center().y(), 70);
    } else {
        double apart = 0;
        for (size_t i = 0; i < picture.left.size(); ++i) apart = std::max(apart, std::abs(double(picture.left[i]) - double(picture.right[i])));
        if (level && apart > 0.05) draw(line(picture.right, 1), second, r.bottom(), 45);
        draw(line(picture.left, 1), color, r.bottom(), wave ? 0 : 60);
    }
    if (m_beat >= 0) crisp::vline(p, r.width() * m_beat / m_graph->beats, 0, r.bottom(), t.text);
    p.restore();
    if (m_less > 0.05f) {
        p.setPen(t.text);
        p.setFont(Theme::monoFont(8.5));
        p.drawText(r.adjusted(0, 0, -6, -5), Qt::AlignRight | Qt::AlignBottom, QStringLiteral("-%1 dB").arg(double(m_less), 0, 'f', 1));
    }
    if (echoes) {
        p.setPen(t.textDim);
        p.setFont(Theme::uiFont(7));
        p.drawText(r.adjusted(0, 2, -5, 0), Qt::AlignRight | Qt::AlignTop, QStringLiteral("L"));
        p.drawText(r.adjusted(0, 0, -5, -2), Qt::AlignRight | Qt::AlignBottom, QStringLiteral("R"));
    }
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

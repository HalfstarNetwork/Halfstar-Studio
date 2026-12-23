#include "Items.h"
#include "ui/Cursors.h"
#include "Hints.h"
#include "core/Gestures.h"
#include "core/Groups.h"
#include "core/Modulation.h"
#include "core/ParamHelp.h"
#include "core/App.h"
#include "ui/ParamMenu.h"
#include "ui/Theme.h"
#include "ui/TrackActions.h"
#include "ui/widgets/Meter.h"

#include <QCursor>
#include <QGuiApplication>
#include <QMenu>
#include <QPainter>
#include <QToolTip>
#include <cmath>

namespace halfstar {

// ===========================================================================
// KnobItem
// ===========================================================================
KnobItem::KnobItem(QQuickItem* parent) : CrispItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setAntialiasing(true);
    setImplicitSize(64, 66);
    setCursor(cursors::of(cursors::Kind::SizeV));
    setAcceptHoverEvents(true);
    setActiveFocusOnTab(true);
    connect(this, &KnobItem::valueChanged, this, [this] { if (hasActiveFocus()) describe(); });
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
    connect(&App::get(), &App::projectChanged, this, &KnobItem::refresh);
    connect(&UiClock::instance(), &UiClock::frame, this, [this] { if (isVisible()) refresh(); });   // follows automation
}

void KnobItem::setParamId(const QString& id) {
    if (id == m_paramId) return;
    m_paramId = id;
    auto& p = App::get().project();
    {
        auto g = p.lock();
        ParamRef r = resolveParam(p, id);
        if (r.valid()) {
            m_info = r.info;
            m_value = *r.value;
            m_label = m_customLabel.isEmpty() ? r.info.name : m_customLabel;
        }
    }

    update();
    emit paramIdChanged();
    emit labelChanged();
}

void KnobItem::setCompact(bool c) {
    m_compact = c;
    setImplicitSize(c ? 28 : 64, c ? 28 : 66);
    update();
    emit compactChanged();
}

void KnobItem::refresh() {
    if (m_paramId.isEmpty() || m_dragging) return;
    auto& p = App::get().project();
    auto g = p.lock();
    if (const bool linked = isLinked(p, m_paramId); linked != m_linked) { m_linked = linked; update(); }
    ParamRef r = resolveParam(p, m_paramId);
    if (r.valid() && *r.value != m_value) { m_value = *r.value; update(); if (hasActiveFocus()) emit valueChanged(); }
}

void KnobItem::write() {
    if (!m_paramId.isEmpty()) Gestures::instance().set(m_paramId, m_value, m_dragging);
}

void KnobItem::setNorm(float n) {
    const float v = m_info.toValue(std::clamp(n, 0.f, 1.f));
    if (v == m_value) return;
    m_value = v;
    write();
    update();
    emit valueChanged();
}

void KnobItem::setValue(double v) {
    setNorm(m_info.toNorm(float(v)));
    if (!m_paramId.isEmpty()) App::get().commit(QStringLiteral("Adjust %1").arg(m_label), true);
}

// "Pan, Kick"
static QString withTrack(const QString& what, int track) {
    auto& p = App::get().project();
    auto g = p.lock();
    const Track* t = p.track(track);
    return t ? QStringLiteral("%1, %2").arg(what, track == MASTER_ID ? QStringLiteral("Master") : t->name) : what;
}

void KnobItem::describe() {
    CrispItem::describe(QAccessible::Dial, m_paramId.startsWith(QStringLiteral("tr/")) ? withTrack(m_label, m_paramId.section(QLatin1Char('/'), 1, 1).toInt()) : m_label, valueText());
}

// Which way a key turns a setting, and how far: 1 a step, 10 a large one, 0.2 with Shift. 0: another key
static float turnOf(const QKeyEvent* e) {
    if (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return 0;
    switch (e->key()) {
    case Qt::Key_Up: case Qt::Key_Right: return e->modifiers() & Qt::ShiftModifier ? 0.2f : 1;
    case Qt::Key_Down: case Qt::Key_Left: return e->modifiers() & Qt::ShiftModifier ? -0.2f : -1;
    case Qt::Key_PageUp: return 10;
    case Qt::Key_PageDown: return -10;
    default: return 0;
    }
}

void KnobItem::keyPressEvent(QKeyEvent* e) {
    if (const float turn = turnOf(e); turn != 0) {
        // Whole numbers go one by one
        const bool whole = m_info.kind != ParamKind::Linear && m_info.kind != ParamKind::Log;
        if (whole) setNorm(m_info.toNorm(std::clamp(m_value + (turn > 0 ? 1.f : -1.f) * std::max(1.f, std::round(std::abs(turn) / 4)), m_info.min, m_info.max)));
        else setNorm(norm() + turn * 0.01f);
        if (!m_paramId.isEmpty()) App::get().commit(QStringLiteral("Adjust %1").arg(m_label), true);
    } else if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) reset();
    else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter || e->key() == Qt::Key_Menu) menu(mapToGlobal(QPointF(0, height())).toPoint());
    else e->ignore();
}

void KnobItem::reset() {
    m_value = m_info.def;
    write();
    update();
    emit valueChanged();
    if (!m_paramId.isEmpty()) App::get().commit(QStringLiteral("Reset %1").arg(m_label));
}

// Knob of a real machine: brushed-metal skirt with a scale, a dark cap with a
// soft top light and a white pointer, sitting on a drop shadow.
static void paintAnalogKnob(QPainter* p, const QRectF& r, float n, bool bipolar, const QColor& valueCol, bool compact) {
    const auto& t = Theme::c();
    const auto& lk = Theme::look();
    const float startA = 225.f, span = -270.f;
    const QPointF c = r.center();
    const qreal R = r.width() / 2.0;
    // scale ticks around the knob
    if (!compact) {
        p->setPen(QPen(t.textDim, 1));
        for (int i = 0; i <= 10; ++i) {
            const double a = (startA + span * i / 10.0) * M_PI / 180.0;
            const QPointF dir(std::cos(a), -std::sin(a));
            p->drawLine(c + dir * (R - 0.5), c + dir * (R - (i % 5 == 0 ? 4.0 : 2.5)));
        }
    }
    // value arc: a thin LED ring just inside the scale
    const qreal ringR = compact ? R - 1 : R - 5.5;
    const QRectF ring(c.x() - ringR, c.y() - ringR, ringR * 2, ringR * 2);
    p->setPen(QPen(QColor(0, 0, 0, t.dark ? 110 : 50), compact ? 2 : 2.2, Qt::SolidLine, Qt::FlatCap));
    p->drawArc(ring, int(startA * 16), int(span * 16));
    const float from = bipolar ? 0.5f : 0.f;
    p->setPen(QPen(valueCol, compact ? 2 : 2.2, Qt::SolidLine, Qt::FlatCap));
    p->drawArc(ring, int((startA + span * from) * 16), int(span * (n - from) * 16));

    const qreal skirtR = ringR - (compact ? 2.5 : 3.0);
    const QRectF skirt(c.x() - skirtR, c.y() - skirtR, skirtR * 2, skirtR * 2);
    // drop shadow
    p->setPen(Qt::NoPen);
    for (int i = 3; i >= 1; --i) {
        p->setBrush(QColor(0, 0, 0, 28));
        p->drawEllipse(skirt.translated(0, i * 0.9).adjusted(-i * 0.4, -i * 0.4, i * 0.4, i * 0.4));
    }
    // brushed-metal skirt (conical gradient) turning with the value
    const QColor metal = lk.knobSkirt.isValid() ? lk.knobSkirt : QColor(0xb9, 0xbc, 0xc2);
    QConicalGradient cg(c, (startA + span * n) + 90);
    for (int i = 0; i <= 8; ++i) cg.setColorAt(i / 8.0, i % 2 ? metal.darker(150) : metal.lighter(118));
    p->setBrush(cg);
    p->setPen(QPen(QColor(0, 0, 0, 140), 0.8));
    p->drawEllipse(skirt);
    // knurled edge: fine radial lines
    p->setPen(QPen(QColor(0, 0, 0, 45), 0.6));
    for (int i = 0; i < 36; ++i) {
        const double a = i * 10 * M_PI / 180.0;
        const QPointF dir(std::cos(a), -std::sin(a));
        p->drawLine(c + dir * skirtR * 0.80, c + dir * (skirtR - 0.6));
    }
    // cap: dark dome lit from above
    const qreal capR = skirtR * 0.74;
    const QColor capCol = lk.knobCap.isValid() ? lk.knobCap : QColor(0x26, 0x27, 0x2b);
    QRadialGradient rg(c + QPointF(-capR * 0.25, -capR * 0.45), capR * 1.5);
    rg.setColorAt(0.0, capCol.lighter(190));
    rg.setColorAt(0.45, capCol.lighter(115));
    rg.setColorAt(1.0, capCol.darker(170));
    p->setBrush(rg);
    p->setPen(QPen(QColor(0, 0, 0, 170), 0.8));
    p->drawEllipse(c, capR, capR);
    // specular rim on the top edge
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(QColor(255, 255, 255, 50), 1));
    p->drawArc(QRectF(c.x() - capR + 1, c.y() - capR + 1, capR * 2 - 2, capR * 2 - 2), 30 * 16, 120 * 16);
    // pointer
    const double a = (startA + span * n) * M_PI / 180.0;
    const QPointF dir(std::cos(a), -std::sin(a));
    const QColor ind = lk.knobIndicator.isValid() ? lk.knobIndicator : QColor(0xf4, 0xf4, 0xf2);
    p->setPen(QPen(ind, compact ? 1.6 : 2.0, Qt::SolidLine, Qt::RoundCap));
    p->drawLine(c + dir * capR * 0.25, c + dir * (skirtR - 1.2));
}

void KnobItem::paint(QPainter* p) {
    paintKnob(p);
    if (!m_linked) return;
    // Something moves it: an LFO, a macro or a controller
    const qreal d = m_compact ? 5 : 6;
    p->setPen(Qt::NoPen);
    p->setBrush(Theme::c().accentWarm);
    p->drawEllipse(QRectF(m_compact ? width() - d : width() / 2 + 14, m_compact ? 0 : 3, d, d));
}

void KnobItem::paintKnob(QPainter* p) {
    const auto& t = Theme::c();
    p->setRenderHint(QPainter::Antialiasing);
    const QColor col = m_color.isValid() ? m_color : t.accent;
    const qreal w = width(), h = height();
    const qreal d = m_compact ? std::min(w, h) - 2 : std::min(w - 22, Theme::look().analogKnob() ? 42.0 : 36.0);
    const QRectF r((w - d) / 2.0, m_compact ? (h - d) / 2.0 : 4.0, d, d);
    const float startA = 225.f, span = -270.f;
    const bool bipolar = m_info.min < 0 && m_info.max > 0;
    const float n = norm();
    if (Theme::look().analogKnob()) {
        paintAnalogKnob(p, r, n, bipolar, col, m_compact);
        if (!m_compact) paintName(p, r.bottom() + 1);
        return;
    }
    p->setPen(QPen(t.dark ? t.border.lighter(125) : t.border.darker(105), m_compact ? 2.5 : 3, Qt::SolidLine, Qt::RoundCap));
    p->drawArc(r.adjusted(3, 3, -3, -3), int(startA * 16), int(span * 16));
    p->setPen(QPen(col, m_compact ? 2.5 : 3, Qt::SolidLine, Qt::RoundCap));
    const float from = bipolar ? 0.5f : 0.f;
    p->drawArc(r.adjusted(3, 3, -3, -3), int((startA + span * from) * 16), int(span * (n - from) * 16));
    const QRectF body = r.adjusted(d * 0.2, d * 0.2, -d * 0.2, -d * 0.2);
    p->setPen(QPen(t.dark ? QColor(0, 0, 0, 90) : QColor(0, 0, 0, 40), 1));
    p->setBrush(t.dark ? t.control.lighter(112) : QColor(255, 255, 255));
    p->drawEllipse(body);
    const float a = (startA + span * n) * float(M_PI) / 180.f;
    const QPointF c = body.center();
    const float rr = float(body.width()) * 0.42f;
    p->setPen(QPen(t.text, 1.6, Qt::SolidLine, Qt::RoundCap));
    p->drawLine(c + QPointF(std::cos(a) * rr * 0.35, -std::sin(a) * rr * 0.35), c + QPointF(std::cos(a) * rr, -std::sin(a) * rr));
    if (!m_compact) paintName(p, r.bottom() + 2);
}

// Under the knob: its name, or its value while it is turned. On two lines where there is room for them,
// otherwise a little smaller rather than cut
void KnobItem::paintName(QPainter* p, double top) const {
    const auto& t = Theme::c();
    const QString text = m_dragging ? valueText() : m_label;
    QFont f = Theme::uiFont(7.5);
    const bool two = height() - top >= 2 * QFontMetrics(f).height();
    if (!two) for (double size = 7.0; size >= 6.5 && QFontMetrics(f).horizontalAdvance(text) > width(); size -= 0.5) f = Theme::uiFont(size);
    p->setFont(f);
    p->setPen(m_dragging ? t.text : t.textDim);
    p->drawText(QRectF(0, top, width(), 28), Qt::AlignHCenter | Qt::AlignTop | (two ? Qt::TextWordWrap : Qt::TextSingleLine),
                QFontMetrics(f).elidedText(text, Qt::ElideRight, int(width() * (two ? 2 : 1))));
}

// A plugin from elsewhere writes its values itself ("1.2 kHz")
QString KnobItem::valueText() const {
    if (m_paramId.contains(QLatin1String("/v/")))
        if (auto* plugin = App::get().engine().pluginOf(m_paramId))
            if (const QString text = plugin->parameterText(m_paramId.section(QLatin1Char('/'), -1).toUInt(), norm()); !text.isEmpty()) return text;
    return m_info.format(m_value);
}

void KnobItem::hoverEnterEvent(QHoverEvent*) {
    if (m_dragging) return;
    const QString what = m_info.help.isEmpty() ? paramHelp(m_info.name, m_info.group) : m_info.help;
    Hints::instance()->enter(this, QStringLiteral("%1 : %2\n%3Drag up or down, or turn the wheel. Double-click: back to normal. Right-click: automation, LFO, macros, MIDI")
                                       .arg(m_label, valueText(), what.isEmpty() ? QString() : what + QLatin1Char('\n')));
}
void KnobItem::hoverLeaveEvent(QHoverEvent*) { Hints::instance()->leave(this); }

void KnobItem::menu(const QPoint& at) {
    QMenu m;
    m.addAction(QStringLiteral("Reset to default"), [this] { reset(); });
    if (!m_paramId.isEmpty()) {
        m.addSeparator();
        addParamActions(m, m_paramId);
    }
    m.exec(at);
}

void KnobItem::mousePressEvent(QMouseEvent* e) {
    Hints::instance()->putAway();
    if (e->button() == Qt::RightButton) { menu(QCursor::pos()); return; }
    m_dragging = true;
    m_last = e->globalPosition();
    m_dragNorm = norm();
    update();
}

void KnobItem::mouseMoveEvent(QMouseEvent* e) {
    if (!m_dragging) return;
    const QPointF gp = e->globalPosition();
    const qreal dy = m_last.y() - gp.y();
    m_last = gp;
    const float speed = (e->modifiers() & Qt::ShiftModifier) ? 0.0015f : 0.006f;
    m_dragNorm = std::clamp(m_dragNorm + float(dy) * speed, 0.f, 1.f);
    setNorm(m_dragNorm);
    QToolTip::showText(gp.toPoint() + QPoint(12, 0), m_label + QStringLiteral(" : ") + valueText());
}

void KnobItem::mouseReleaseEvent(QMouseEvent*) {
    if (!m_dragging) return;
    m_dragging = false;
    update();
    Gestures::instance().release(m_paramId);
    if (!m_paramId.isEmpty()) App::get().commit(QStringLiteral("Adjust %1").arg(m_label));
}

void KnobItem::mouseDoubleClickEvent(QMouseEvent*) { reset(); }

void KnobItem::wheelEvent(QWheelEvent* e) {
    const float step = (e->angleDelta().y() > 0 ? 1.f : -1.f) *
                       ((m_info.kind == ParamKind::Int) ? 1.f / std::max(1.f, m_info.max - m_info.min) : 0.02f);
    setNorm(norm() + step);
    if (!m_paramId.isEmpty()) App::get().commit(QStringLiteral("Adjust %1").arg(m_label));
    e->accept();
}

// ===========================================================================
// FaderItem — fader law: position (0..1) ↔ dB, top of the travel is +3 dB
// ===========================================================================
static const float kPos[] = { 0.f, 0.07f, 0.22f, 0.40f, 0.58f, 0.74f, 0.89f, 1.f };
static const float kDb[] = { -90.f, -60.f, -36.f, -24.f, -12.f, -6.f, 0.f, 3.f };
static constexpr int kPoints = 8;

static float posToDb(float p) {
    p = std::clamp(p, 0.f, 1.f);
    for (int i = 1; i < kPoints; ++i)
        if (p <= kPos[i]) return kDb[i - 1] + (p - kPos[i - 1]) / (kPos[i] - kPos[i - 1]) * (kDb[i] - kDb[i - 1]);
    return 3.f;
}
static float dbToPos(float db) {
    db = std::clamp(db, -90.f, 3.f);
    for (int i = 1; i < kPoints; ++i)
        if (db <= kDb[i]) return kPos[i - 1] + (db - kDb[i - 1]) / (kDb[i] - kDb[i - 1]) * (kPos[i] - kPos[i - 1]);
    return 1.f;
}
static float gainToPos(float g) { return g <= 1e-5f ? 0.f : dbToPos(20.f * std::log10(g)); }
static float posToGain(float p) { return p <= 0.001f ? 0.f : std::pow(10.f, posToDb(p) / 20.f); }
// The engine's gain is volume² × 1.4125 (+3 dB at the top)
static float volumeToGain(float v) { return v * v * 1.4125f; }
static float gainToVolume(float g) { return std::sqrt(std::max(0.f, g) / 1.4125f); }

FaderItem::FaderItem(QQuickItem* parent) : CrispItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setAntialiasing(true);
    setImplicitSize(56, 220);
    setCursor(cursors::of(cursors::Kind::SizeV));
    setAcceptHoverEvents(true);
    setActiveFocusOnTab(true);
    connect(this, &FaderItem::readoutChanged, this, [this] { if (hasActiveFocus()) describe(); });

    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
    connect(&App::get(), &App::projectChanged, this, &FaderItem::readGain);
    connect(&Gestures::instance(), &Gestures::moved, this, [this](const QString& id) { if (id == QStringLiteral("tr/%1/vol").arg(m_track)) readGain(); });
    connect(&UiClock::instance(), &UiClock::tick, this, [this] {
        if (m_track < 0 || !isVisible()) return;
        bool changed = false;
        for (int c = 0; c < 2; ++c) {
            const float peak = App::get().engine().trackPeak(m_track, c);
            const float lv = peak <= 1e-5f ? 0.f : dbToPos(std::min(20.f * std::log10(peak), 3.f));
            const float nl = lv > m_level[c] ? lv : std::max(lv, m_level[c] - 0.025f);
            if (std::abs(nl - m_level[c]) > 0.001f) changed = true;
            m_level[c] = nl;
            if (nl >= m_hold[c]) { m_hold[c] = nl; m_holdAge[c] = 0; }
            else if (++m_holdAge[c] > 40) { m_hold[c] = std::max(0.f, m_hold[c] - 0.015f); changed = true; }
        }
        if (changed) update();
    });
}

void FaderItem::setTrackId(int id) {
    if (id == m_track) return;
    m_track = id;
    readGain();
    emit trackIdChanged();
}

void FaderItem::readGain() {
    if (m_drag || m_track < 0) return;
    float v = 0.8f;
    {
        auto& p = App::get().project();
        auto g = p.lock();
        if (const Track* t = p.track(m_track)) v = t->volume;
    }
    const float g = volumeToGain(v);
    if (std::abs(g - m_gain) > 1e-6f) { m_gain = g; update(); emit readoutChanged(); }
}

void FaderItem::setGain(float g, bool writeIt) {
    m_gain = std::clamp(g, 0.f, 1.4125f);
    if (writeIt) {
        Gestures::instance().set(QStringLiteral("tr/%1/vol").arg(m_track), gainToVolume(m_gain), m_drag);
    }
    update();
    emit readoutChanged();
}

QString FaderItem::readout() const {
    if (m_gain <= 1e-5f) return QStringLiteral("-inf");
    return QString::number(20.f * std::log10(m_gain), 'f', 1);
}

QRectF FaderItem::travel() const { return QRectF(0, 10, width(), height() - 20); }
float FaderItem::yForPos(float p) const { const QRectF t = travel(); return float(t.bottom() - p * t.height()); }
float FaderItem::posForY(float y) const { const QRectF t = travel(); return std::clamp(float((t.bottom() - y) / t.height()), 0.f, 1.f); }

void FaderItem::paint(QPainter* p) {
    const auto& t = Theme::c();
    const qreal w = width();
    const qreal slotX = std::round(w * 0.46);
    const qreal meterX = slotX + 15;
    const qreal meterW = 4;
    const QRectF tr = travel();
    const QColor well = t.dark ? QColor(0x1b, 0x1c, 0x1f) : QColor(0xd4, 0xd6, 0xdc);

    // dB scale
    QFont f = Theme::uiFont(7);
    p->setFont(f);
    for (int db : { 3, 0, -6, -12, -24, -36, -60 }) {
        const qreal y = yForPos(dbToPos(float(db)));
        p->setPen(t.textDim);
        p->drawText(QRectF(0, y - 6, slotX - 15, 12), Qt::AlignRight | Qt::AlignVCenter,
                    db > 0 ? QStringLiteral("+%1").arg(db) : QString::number(std::abs(db)));
        p->setPen(t.border);
        p->drawLine(QPointF(slotX - 13, y), QPointF(slotX - 11, y));
    }
    const bool analog = Theme::look().analogFader();
    // slot
    p->setRenderHint(QPainter::Antialiasing, false);
    if (analog) {
        // recessed groove with an inner shadow
        const QRectF g(slotX - 2.5, tr.top() - 3, 6, tr.height() + 7);
        p->setRenderHint(QPainter::Antialiasing, true);
        QLinearGradient lg(g.topLeft(), g.topRight());
        lg.setColorAt(0, QColor(0, 0, 0));
        lg.setColorAt(0.5, QColor(0x18, 0x18, 0x1b));
        lg.setColorAt(1, QColor(0x30, 0x31, 0x35));
        p->setPen(QPen(t.dark ? QColor(255, 255, 255, 18) : QColor(255, 255, 255, 160), 1));
        p->setBrush(lg);
        p->drawRoundedRect(g, 3, 3);
        p->setRenderHint(QPainter::Antialiasing, false);
    } else {
        p->fillRect(QRectF(slotX - 1, tr.top(), 3, tr.height() + 1), well);
    }
    // meters
    const float clip = dbToPos(0.f), amber = dbToPos(-6.f);
    for (int c = 0; c < 2; ++c) {
        const QRectF bar(meterX + c * (meterW + 1), tr.top(), meterW, tr.height() + 1);
        p->fillRect(bar, well);
        if (m_level[c] > 0.f) {
            const qreal top = yForPos(m_level[c]);
            const qreal yAmber = yForPos(amber), yClip = yForPos(clip);
            p->fillRect(QRectF(bar.left(), std::max(top, yAmber), meterW, bar.bottom() - std::max(top, yAmber)), t.meterLow);
            if (top < yAmber) p->fillRect(QRectF(bar.left(), std::max(top, yClip), meterW, yAmber - std::max(top, yClip)), t.meterMid);
            if (top < yClip) p->fillRect(QRectF(bar.left(), top, meterW, yClip - top), t.meterHigh);
        }
        if (m_hold[c] > 0.f) p->fillRect(QRectF(bar.left(), yForPos(m_hold[c]), meterW, 1), m_hold[c] >= clip ? t.meterHigh : t.textDim);
    }
    // cap
    p->setRenderHint(QPainter::Antialiasing, true);
    const qreal cy = yForPos(gainToPos(m_gain));
    if (analog) {
        // console fader cap: shadow, ridged grey body, white centre line
        const QRectF cap(slotX - 12.5, cy - 14, 26, 28);
        p->setPen(Qt::NoPen);
        for (int i = 4; i >= 1; --i) {
            p->setBrush(QColor(0, 0, 0, 30));
            p->drawRoundedRect(cap.translated(0, i * 1.1).adjusted(-i * 0.5, 0, i * 0.5, i * 0.3), 3, 3);
        }
        const QColor body = Theme::look().faderCap.isValid() ? Theme::look().faderCap : QColor(0x8e, 0x91, 0x97);
        QLinearGradient lg(cap.topLeft(), cap.bottomLeft());
        lg.setColorAt(0.0, body.lighter(150));
        lg.setColorAt(0.42, body.lighter(105));
        lg.setColorAt(0.5, body.darker(135));
        lg.setColorAt(0.58, body.lighter(105));
        lg.setColorAt(1.0, body.darker(160));
        p->setBrush(lg);
        p->setPen(QPen(QColor(0, 0, 0, 180), 0.8));
        p->drawRoundedRect(cap, 2.5, 2.5);
        // ridges
        for (int i = 0; i < 4; ++i) {
            const qreal yy = cap.top() + 4 + i * 2.2;
            p->setPen(QPen(QColor(0, 0, 0, 70), 0.8));
            p->drawLine(QPointF(cap.left() + 3, yy), QPointF(cap.right() - 3, yy));
            p->drawLine(QPointF(cap.left() + 3, cap.bottom() - 4 - i * 2.2), QPointF(cap.right() - 3, cap.bottom() - 4 - i * 2.2));
        }
        p->setPen(QPen(QColor(0xf6, 0xf6, 0xf4), 1.6));
        p->drawLine(QPointF(cap.left() + 2, cy), QPointF(cap.right() - 2, cy));
        return;
    }
    const QRectF cap(slotX - 10.5, cy - 9.5, 22, 19);
    p->setPen(QPen(t.dark ? QColor(0x15, 0x16, 0x18) : QColor(0xa6, 0xaa, 0xb3), 1));
    p->setBrush(t.dark ? QColor(0xc9, 0xcb, 0xd0) : QColor(0xfd, 0xfd, 0xfe));
    p->drawRoundedRect(cap, 3, 3);
    p->setPen(QPen(t.dark ? QColor(0x2a, 0x2b, 0x2f) : QColor(0x55, 0x58, 0x60), 1));
    p->drawLine(QPointF(cap.left() + 3, cy), QPointF(cap.right() - 3, cy));
}

void FaderItem::hoverEnterEvent(QHoverEvent*) {
    if (!m_drag) Hints::instance()->enter(this, QStringLiteral("Volume : %1 dB\nDrag the fader, Ctrl for fine changes. Double-click: back to normal. Right-click: automation, LFO, macros, MIDI. Keep the meter out of the red").arg(readout()));
}
void FaderItem::hoverLeaveEvent(QHoverEvent*) { Hints::instance()->leave(this); }

void FaderItem::mousePressEvent(QMouseEvent* e) {
    Hints::instance()->putAway();
    if (e->button() == Qt::RightButton) {
        QMenu m;
        addParamActions(m, QStringLiteral("tr/%1/vol").arg(m_track));
        m.exec(QCursor::pos());
        return;
    }
    const float cy = yForPos(gainToPos(m_gain));
    const float y = float(e->position().y());
    m_lastY = y;
    m_drag = true;
    if (std::abs(y - cy) <= (Theme::look().analogFader() ? 14 : 10)) m_grabOffset = y - cy;
    else { m_grabOffset = 0; setGain(posToGain(posForY(y)), true); }
}

double FaderItem::value() const { return m_gain <= 1e-5f ? from() : 20 * std::log10(double(m_gain)); }

void FaderItem::setValue(double db) {
    setGain(db <= from() ? 0.f : std::pow(10.f, float(std::min(db, to())) / 20.f), true);
    App::get().commit(QStringLiteral("Volume"), true);
}

void FaderItem::describe() { CrispItem::describe(QAccessible::Slider, withTrack(QStringLiteral("Volume"), m_track), readout() + QStringLiteral(" dB")); }

void FaderItem::keyPressEvent(QKeyEvent* e) {
    // Half a decibel at a time; from the very bottom, as the fader does
    if (const float turn = turnOf(e); turn != 0) {
        const float pos = gainToPos(m_gain);
        if (pos > kPos[1]) setValue(std::round((value() + turn * 0.5) * 10) / 10);
        else setValue(turn > 0 ? kDb[1] + 1 : from());
    } else if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) {
        setGain(volumeToGain(0.8f), true);
        App::get().commit(QStringLiteral("Volume"));
    } else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter || e->key() == Qt::Key_Menu) {
        QMenu m;
        addParamActions(m, QStringLiteral("tr/%1/vol").arg(m_track));
        m.exec(mapToGlobal(QPointF(0, height() / 2)).toPoint());
    } else e->ignore();
}

void FaderItem::mouseMoveEvent(QMouseEvent* e) {
    if (!m_drag) return;
    const float y = float(e->position().y());
    float pos;
    if (e->modifiers() & Qt::ControlModifier) pos = gainToPos(m_gain) - (y - m_lastY) * 0.2f / float(std::max(1.0, travel().height()));
    else pos = posForY(y - m_grabOffset);
    m_lastY = y;
    setGain(posToGain(pos), true);
    QToolTip::showText(e->globalPosition().toPoint(), readout() + QStringLiteral(" dB"));
}

void FaderItem::mouseReleaseEvent(QMouseEvent*) {
    if (!m_drag) return;
    m_drag = false;
    Gestures::instance().release(QStringLiteral("tr/%1/vol").arg(m_track));
    App::get().commit(QStringLiteral("Volume"));
}

void FaderItem::mouseDoubleClickEvent(QMouseEvent*) {
    setGain(volumeToGain(0.8f), true);
    App::get().commit(QStringLiteral("Volume"));
}

void FaderItem::wheelEvent(QWheelEvent* e) {
    const float step = (e->modifiers() & Qt::ControlModifier) ? 0.005f : 0.02f;
    setGain(posToGain(std::clamp(gainToPos(m_gain) + (e->angleDelta().y() > 0 ? step : -step), 0.f, 1.f)), true);
    App::get().commit(QStringLiteral("Volume"));
    e->accept();
}

// ===========================================================================
// TrackListModel
// ===========================================================================
TrackListModel::TrackListModel(QObject* parent) : QAbstractListModel(parent) {
    connect(this, &TrackListModel::includeMasterChanged, this, &TrackListModel::reload);
    auto& a = App::get();
    connect(&a, &App::projectChanged, this, &TrackListModel::reload);
    connect(&a, &App::trackSelected, this, [this] {
        if (!m_rows.empty()) emit dataChanged(index(0), index(int(m_rows.size()) - 1), { SelectedRole, CurrentRole });
    });
    reload();
}

void TrackListModel::reload() {
    std::vector<Row> rows;
    {
        auto& p = App::get().project();
        auto g = p.lock();
        int n = 0;
        for (auto& t : p.tracks) {
            ++n;
            if (m_fold && groups::hidden(p, t.id)) continue;
            const int inside = t.group ? int(groups::members(p, t.id).size()) : 0;
            rows.push_back({ t.id, t.name, t.color, int(t.kind), t.output == NO_OUTPUT ? QStringLiteral("Not heard") : trackKindLabel(t), n, t.muted, t.solo, false, t.isInstrument() });
            Row& row = rows.back();
            row.group = t.group;
            row.folded = t.folded;
            if (t.group) row.kindLabel = inside == 1 ? QStringLiteral("1 track") : QStringLiteral("%1 tracks").arg(inside);
            for (const int g : groups::parents(p, t.id)) row.groups << p.track(g)->color;
        }
        if (m_master)
            rows.push_back({ MASTER_ID, QStringLiteral("Master"), QColor(), int(TrackKind::Bus), QStringLiteral("Master"), 0,
                             p.master.muted, false, true, false });
    }
    // same tracks: update in place, otherwise reset
    bool same = rows.size() == m_rows.size();
    for (size_t i = 0; same && i < rows.size(); ++i) same = rows[i].id == m_rows[i].id;
    if (same) {
        m_rows = std::move(rows);
        if (!m_rows.empty()) emit dataChanged(index(0), index(int(m_rows.size()) - 1));
        return;
    }
    beginResetModel();
    m_rows = std::move(rows);
    endResetModel();
    emit countChanged();
}

QVariant TrackListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= int(m_rows.size())) return {};
    const Row& r = m_rows[size_t(index.row())];
    switch (role) {
    case IdRole: return r.id;
    case NameRole: return r.name;
    case ColorRole: return r.color;
    case KindRole: return r.kind;
    case KindLabelRole: return r.kindLabel;
    case NumberRole: return r.number;
    case MutedRole: return r.muted;
    case SoloRole: return r.solo;
    case SelectedRole: return App::get().selectedTracks().count(r.id) > 0;
    case CurrentRole: return App::get().selectedTrack() == r.id;
    case IsMasterRole: return r.master;
    case IsInstrumentRole: return r.instrument;
    case IsGroupRole: return r.group;
    case FoldedRole: return r.folded;
    case GroupColorsRole: return r.groups;
    default: return {};
    }
}

QHash<int, QByteArray> TrackListModel::roleNames() const {
    return { { IdRole, "trackId" }, { NameRole, "name" }, { ColorRole, "trackColor" }, { KindRole, "kind" },
             { KindLabelRole, "kindLabel" }, { NumberRole, "number" }, { MutedRole, "muted" }, { SoloRole, "solo" },
             { SelectedRole, "selected" }, { CurrentRole, "current" }, { IsMasterRole, "isMaster" }, { IsInstrumentRole, "isInstrument" },
             { IsGroupRole, "isGroup" }, { FoldedRole, "folded" }, { GroupColorsRole, "groupColors" } };
}

void TrackListModel::select(int id) { App::get().selectTrack(id); }
void TrackListModel::pick(int id) {
    const auto keys = QGuiApplication::keyboardModifiers();
    App::get().pickTrack(id, keys & Qt::ControlModifier, keys & Qt::ShiftModifier);
}

void TrackListModel::setMuted(int id, bool on) { setMute(id, on); }
void TrackListModel::setSolo(int id, bool) { toggleSolo(id, QGuiApplication::keyboardModifiers() & Qt::ControlModifier); }
void TrackListModel::fold(int id, bool folded) { foldGroup(id, folded); }
void TrackListModel::move(int id, int beforeId) { moveTrack(id, beforeId); }
void TrackListModel::showMenu(int id) { showTrackMenu(id, QCursor::pos()); }
void TrackListModel::dropOn(int trackId, const QStringList& items) {
    for (const QString& it : items) {
        if (dropOnTrack(trackId, it)) trackId = 0;   // several items: the first replaces, the others add tracks
    }
}

void TrackListModel::showAddMenu() {
    QMenu m;
    fillAddTrackMenu(&m);
    m.exec(QCursor::pos());
}
void TrackListModel::openInstrument(int id) { App::get().openInstrument(id); }

} // namespace halfstar

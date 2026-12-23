// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "VoiceView.h"
#include "core/App.h"
#include "core/Warp.h"
#include "ui/Theme.h"
#include "ui/widgets/Meter.h"

#include <QFileInfo>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QThreadPool>
#include <algorithm>
#include <cmath>

namespace halfstar {

static bool isBlack(int key) { const int k = key % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }

VoiceView::VoiceView(QQuickItem* parent) : CanvasItem(parent) {
    auto& a = App::get();
    connect(&a, &App::projectChanged, this, &VoiceView::follow);
    connect(&a, &App::clipSelected, this, &VoiceView::follow);
    connect(&a, &App::trackSelected, this, &VoiceView::follow);
    connect(&UiClock::instance(), &UiClock::tick, this, [this] {
        const double at = App::get().engine().positionTicks();
        if (isVisible() && std::abs(at - m_playhead) * m_scale > 0.5) update();
    });
    connect(this, &QQuickItem::visibleChanged, this, &VoiceView::showVoice);
    follow();
}

double VoiceView::tickOf(double seconds) const {
    const double tick = m_shown.tempoSync && m_shown.sourceBpm > 1 ? warp::tickAt(m_shown, seconds) : seconds * m_bpm * PPQ / 60;
    return m_shown.start - m_shown.offset + tick;
}

void VoiceView::follow() {
    auto& a = App::get();
    Clip c;
    double bpm = 120;
    {
        auto g = a.project().lock();
        const Clip* now = a.project().clip(a.selectedClip());
        // Nothing else is chosen: the last voice stays, or the first one of the track
        if (!now || now->type != ClipType::Audio) now = a.project().clip(m_clip);
        if (!now || now->type != ClipType::Audio)
            for (const Clip& k : a.project().clips) if (k.type == ClipType::Audio && k.track == a.selectedTrack()) { now = &k; break; }
        if (now && now->type == ClipType::Audio) { c = *now; bpm = a.project().tempoAt(now->start); }
    }
    const bool other = c.id != m_clip || c.audioPath != m_path;
    m_clip = c.id;
    m_path = c.audioPath;
    m_shown = c;
    m_bpm = bpm;
    m_from = c.start;
    m_to = c.start + c.length;
    m_name = !c.id ? QString() : c.name.isEmpty() ? QFileInfo(c.audioPath).completeBaseName() : c.name;
    if (other) {
        m_contour = nullptr;
        m_sung.clear();
        m_notes.clear();
        selection.clear();
        m_drag = Drag::None;
        const int asked = ++m_asked;
        m_listening = c.id != 0;
        if (m_listening) {      // a long take needs a few seconds
            QPointer<VoiceView> self(this);
            QThreadPool::globalInstance()->start([self, asked, path = m_path] {
                auto contour = voice::contourOf(path);
                QMetaObject::invokeMethod(&App::get(), [self, asked, contour] {
                    if (!self || self->m_asked != asked) return;
                    self->m_contour = contour;
                    self->heard();
                }, Qt::QueuedConnection);
            });
        }
    } else if (m_drag != Drag::Move) {
        heard();
    }
    contentChanged();
    emit stateChanged();
}

void VoiceView::heard() {
    if (!m_contour) return;     // still listening
    const bool first = m_listening;
    m_listening = false;
    if (m_sung.empty()) m_sung = voice::notes(*m_contour);
    if (!m_shown.voice.empty()) m_notes = m_shown.voice;
    else {
        m_notes.clear();
        for (const auto& n : m_sung) m_notes.push_back({ n.from, n.to, n.pitch, n.pitch, 0 });
    }
    std::erase_if(selection, [this](int i) { return i >= int(m_notes.size()); });
    contentChanged();
    if (first) m_toShow = true;
    showVoice();
    emit stateChanged();
}

// The whole clip, at the height of the voice. The voice may be known before the tab is on the screen: it waits for it
void VoiceView::showVoice() {
    if (!m_toShow || !m_contour || !isVisible() || width() < 200 || height() < 60) return;
    m_toShow = false;
    std::vector<float> all;
    for (const VoiceNote& n : m_notes) if (visible(n)) all.push_back(n.target);
    if (all.empty()) return;
    std::nth_element(all.begin(), all.begin() + long(all.size() / 2), all.end());
    m_scale = std::clamp((width() - KEYS_W - 20) / std::max(1.0, m_to - m_from), 0.3, 2.0);
    contentChanged();
    setScrollX(0);
    setScrollY(yOf(all[all.size() / 2]) - height() / 2);
}

void VoiceView::geometryChange(const QRectF& n, const QRectF& o) {
    CanvasItem::geometryChange(n, o);
    showVoice();
}

void VoiceView::wait() {
    if (m_clip && !m_contour) { m_contour = voice::contourOf(m_path); ++m_asked; heard(); }
}

QString VoiceView::message() const {
    if (!m_clip) return QStringLiteral("Click a recording in the Arrangement: a voice, or an instrument that plays one note at a time.");
    if (m_listening) return QStringLiteral("Listening…");
    return m_notes.empty() ? QStringLiteral("No sung note was heard in this sound. It works with one voice at a time, without music behind it.") : QString();
}

bool VoiceView::visible(const VoiceNote& n) const { return tickOf(n.to) > m_from && tickOf(n.from) < m_to; }

std::vector<int> VoiceView::chosen() const {
    if (!selection.empty()) return { selection.begin(), selection.end() };
    std::vector<int> all;
    for (int i = 0; i < int(m_notes.size()); ++i) if (visible(m_notes[size_t(i)])) all.push_back(i);
    return all;
}

bool VoiceView::moved() const {
    const auto all = chosen();
    return std::any_of(all.begin(), all.end(), [this](int i) { return m_notes[size_t(i)].moved(); });
}

double VoiceView::vibrato() const {
    double sum = 0;
    const auto all = chosen();
    for (const int i : all) sum += 1 - double(m_notes[size_t(i)].steady);
    return all.empty() ? 100 : std::round(100 * sum / double(all.size()));
}

// ---------------------------------------------------------------------------
// Edits
// ---------------------------------------------------------------------------
void VoiceView::store(const QString& label) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Clip* c = a.project().clip(m_clip);
        if (!c || c->type != ClipType::Audio) return;
        const bool any = std::any_of(m_notes.begin(), m_notes.end(), [](const VoiceNote& n) { return n.moved(); });
        c->voice = any ? m_notes : std::vector<VoiceNote> {};
    }
    a.notifyChanged(true);
    a.commit(label);
}

void VoiceView::edit(const std::function<void(VoiceNote&)>& fn, const QString& label) {
    if (m_notes.empty()) return;
    for (const int i : chosen()) {
        VoiceNote& n = m_notes[size_t(i)];
        fn(n);
        n.target = std::clamp(n.target, float(LOW), float(HIGH));
        n.steady = std::clamp(n.steady, 0.f, 1.f);
    }
    if (!label.isEmpty()) store(label);
    emit stateChanged();
    update();
}

void VoiceView::toKeys(double strength) {
    int root;
    ScaleType scale;
    { auto& p = App::get().project(); auto g = p.lock(); root = p.scaleRoot; scale = p.scale; }
    edit([&](VoiceNote& n) {
        float best = 0, nearest = 1e9f;
        for (int k = LOW; k <= HIGH; ++k) {
            if (scale != ScaleType::None && !noteInScale(k, root, scale)) continue;
            if (const float d = std::abs(float(k) - n.target); d < nearest) { nearest = d; best = float(k); }
        }
        n.target += (best - n.target) * float(strength);
    }, QStringLiteral("Tune the voice"));
}

void VoiceView::setVibrato(double percent, bool done) { edit([&](VoiceNote& n) { n.steady = float(1 - percent / 100); }, done ? QStringLiteral("Vibrato of the voice") : QString()); }
void VoiceView::asSung() { edit([](VoiceNote& n) { n.target = n.pitch; n.steady = 0; }, QStringLiteral("As it was sung")); }
void VoiceView::transpose(int semitones) { edit([&](VoiceNote& n) { n.target += float(semitones); }, QStringLiteral("Move notes of the voice")); }

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
QSize VoiceView::contentSize() const { return { int(KEYS_W + (m_to - m_from) * m_scale) + 20, int(RULER_H + (HIGH - LOW + 1) * m_keyH) }; }

void VoiceView::paintCanvas(QPainter& p, const QRect& vis) {
    const auto& t = Theme::c();
    auto& a = App::get();
    TimeSignature meter;
    int root;
    ScaleType scale;
    { auto g = a.project().lock(); meter = a.project().meter; root = a.project().scaleRoot; scale = a.project().scale; }
    crisp::fill(p, vis, t.panel);
    const double right = std::min(double(vis.right()) + 1, xOf(m_to));
    if (m_clip) {
        // Keys: those of the scale of the project are lighter
        for (int key = LOW; key <= HIGH; ++key) {
            const QRectF r(std::max(double(vis.left()), double(KEYS_W)), std::round(yOf(key + 0.5)), right, m_keyH);
            if (r.bottom() < vis.top() || r.top() > vis.bottom()) continue;
            const bool light = scale == ScaleType::None ? !isBlack(key) : noteInScale(key, root, scale);
            crisp::fill(p, QRectF(r.left(), r.top(), right - r.left(), m_keyH), light ? t.panel.lighter(t.dark ? 118 : 101) : t.panel.darker(t.dark ? 112 : 105));
            crisp::fill(p, QRectF(r.left(), r.top(), right - r.left(), 1), t.border);
        }
        const int pulse = meter.pulseTicks(), bar = meter.barTicks(), step = pulse * m_scale > 14 ? pulse : bar;
        for (int tick = int(m_from) / step * step; tick < m_to; tick += step) {
            const double x = xOf(tick);
            if (x < scrollX + KEYS_W || x > vis.right() + 1) continue;
            QColor line = t.border;
            if (tick % bar == 0) line = t.dark ? t.border.lighter(170) : t.border.darker(125);
            crisp::fill(p, QRectF(std::round(x), vis.top(), 1, vis.height()), line);
        }
    }
    if (m_contour) {
        p.setRenderHint(QPainter::Antialiasing);
        float loudest = 1e-3f;
        for (const float l : m_contour->level) loudest = std::max(loudest, l);
        for (int i = 0; i < int(m_notes.size()); ++i) {
            const VoiceNote& n = m_notes[size_t(i)];
            const double x0 = xOf(tickOf(n.from)), x1 = xOf(tickOf(n.to));
            if (x1 < scrollX + KEYS_W || x0 > vis.right() || !visible(n)) continue;
            // As it will be heard: thick where it is loud, around its pitch
            QPainterPath upper, sung;
            std::vector<QPointF> lower;
            const int from = int(n.from / voice::STEP), to = std::min(int(n.to / voice::STEP), int(m_contour->pitch.size()) - 1);
            bool begun = false;
            for (int k = from; k <= to; ++k) {
                const float now = m_contour->pitch[size_t(k)];
                if (now < 0) continue;
                const double x = std::clamp(xOf(tickOf(k * voice::STEP)), x0, x1);
                const double y = yOf(n.target + (1 - n.steady) * std::clamp(now - n.pitch, -2.f, 2.f));
                const double half = std::max(1.5, std::sqrt(double(m_contour->level[size_t(k)] / loudest)) * m_keyH * 0.42);
                const QPointF was(x, yOf(now));
                if (!begun) { upper.moveTo(x, y - half); sung.moveTo(was); begun = true; }
                else { upper.lineTo(x, y - half); sung.lineTo(was); }
                lower.push_back({ x, y + half });
            }
            if (!begun) continue;
            for (auto it = lower.rbegin(); it != lower.rend(); ++it) upper.lineTo(*it);
            upper.closeSubpath();
            const bool on = selection.count(i) > 0;
            // The key it goes to
            QColor box = t.accent;
            box.setAlpha(on ? 60 : 24);
            p.setPen(on ? QPen(t.accent, 1.2) : QPen(Qt::NoPen));
            p.setBrush(box);
            p.drawRoundedRect(QRectF(x0, yOf(n.target) - m_keyH / 2, x1 - x0, m_keyH), 4, 4);
            QColor fill = n.moved() ? t.accent : (t.dark ? QColor(0xb8, 0xbd, 0xc6) : QColor(0x6a, 0x70, 0x7a));
            p.setPen(Qt::NoPen);
            p.setBrush(fill);
            p.drawPath(upper);
            if (n.moved()) {
                p.setPen(QPen(t.textDim, 1));
                p.setBrush(Qt::NoBrush);
                p.drawPath(sung);
            }
            if (x1 - x0 > 34) {
                const int key = int(std::lround(n.target)), cents = int(std::lround((n.target - float(key)) * 100));
                p.setFont(Theme::uiFont(7.5, QFont::Medium));
                p.setPen(t.textDim);
                p.drawText(QPointF(x0 + 2, yOf(n.target) - m_keyH / 2 - 3), noteName(key) + (std::abs(cents) > 4 && x1 - x0 > 62 ? QStringLiteral(" %1%2").arg(cents > 0 ? QStringLiteral("+") : QString()).arg(cents) : QString()));
            }
        }
        p.setRenderHint(QPainter::Antialiasing, false);
    }
    if (m_drag == Drag::Band) {
        QColor c = t.accent;
        c.setAlpha(40);
        const QRectF r = QRectF(m_press, m_at).normalized();
        p.fillRect(r, c);
        p.setPen(t.accent);
        p.drawRect(r);
    }
    m_playhead = a.engine().shownTicks();
    if (const double x = xOf(m_playhead); m_clip && x >= scrollX + KEYS_W && m_playhead <= m_to) crisp::fill(p, QRectF(std::round(x), vis.top(), 1, vis.height()), t.text);

    // Keyboard, then the bars, over what scrolls
    crisp::fill(p, QRectF(scrollX, vis.top(), KEYS_W, vis.height()), t.panel);
    p.setFont(Theme::uiFont(8));
    for (int key = LOW; key <= HIGH; ++key) {
        const QRectF r(scrollX, std::round(yOf(key + 0.5)), KEYS_W - 1, m_keyH);
        if (r.bottom() < vis.top() || r.top() > vis.bottom()) continue;
        crisp::fill(p, r.adjusted(0, 0, 0, -1), isBlack(key) ? (t.dark ? QColor(0x2a, 0x2c, 0x31) : QColor(0x55, 0x59, 0x62)) : (t.dark ? QColor(0xcf, 0xd2, 0xd8) : QColor(0xff, 0xff, 0xff)));
        if (key % 12 == 0 || m_keyH >= 14) {
            p.setPen(isBlack(key) ? QColor(0xb0, 0xb4, 0xbc) : QColor(0x33, 0x36, 0x3c));
            p.drawText(r.adjusted(0, 0, -6, -1), Qt::AlignRight | Qt::AlignVCenter, noteName(key));
        }
    }
    crisp::fill(p, QRectF(vis.left(), scrollY, vis.width(), RULER_H), t.panel);
    crisp::fill(p, QRectF(vis.left(), scrollY + RULER_H - 1, vis.width(), 1), t.border);
    if (m_clip) {
        const int bar = meter.barTicks(), every = bar * m_scale > 26 ? 1 : bar * m_scale > 7 ? 4 : 16;
        p.setPen(t.textDim);
        for (int n = int(m_from) / bar; n * bar < m_to; ++n) {
            const double x = xOf(n * bar);
            if (n % every || x < scrollX + KEYS_W || x > vis.right()) continue;
            p.drawText(QPointF(x + 4, scrollY + 16), QString::number(n + 1));
        }
        if (const double x = xOf(m_playhead); x >= scrollX + KEYS_W && m_playhead <= m_to) crisp::fill(p, QRectF(std::round(x) - 1, scrollY + RULER_H - 8, 3, 8), t.text);
    }
    crisp::fill(p, QRectF(scrollX, scrollY, KEYS_W, RULER_H), t.panel);
}

// ---------------------------------------------------------------------------
// Mouse and keys
// ---------------------------------------------------------------------------
int VoiceView::noteAt(const QPointF& pt) const {
    for (int i = int(m_notes.size()) - 1; i >= 0; --i) {
        const VoiceNote& n = m_notes[size_t(i)];
        if (visible(n) && pt.x() >= xOf(tickOf(n.from)) && pt.x() <= xOf(tickOf(n.to)) && std::abs(pt.y() - yOf(n.target)) <= std::max(m_keyH * 0.7, 7.0)) return i;
    }
    return -1;
}

void VoiceView::canvasPress(QMouseEvent* e) {
    forceActiveFocus();
    if (e->button() != Qt::LeftButton || !m_clip) return;
    const QPointF pt = e->position();
    m_press = m_at = pt;
    if (pt.y() < scrollY + RULER_H) {
        m_drag = Drag::Seek;
        canvasMove(e);
        return;
    }
    if (pt.x() < scrollX + KEYS_W) return;
    const int i = noteAt(pt);
    const bool more = e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier);
    if (i < 0) {
        m_bandStart = more ? selection : std::set<int> {};
        selection = m_bandStart;
        m_drag = Drag::Band;
    } else {
        if (more && selection.count(i)) { selection.erase(i); emit stateChanged(); update(); return; }
        if (!more && !selection.count(i)) selection.clear();
        selection.insert(i);
        m_drag = Drag::Move;
        m_grabbed = i;
        m_before = m_notes;
        m_changed = false;
    }
    emit stateChanged();
    update();
}

void VoiceView::canvasMove(QMouseEvent* e) {
    const QPointF pt = e->position();
    m_at = pt;
    if (m_drag == Drag::None) { setCursor(cursors::of(pt.x() > scrollX + KEYS_W && pt.y() > scrollY + RULER_H && noteAt(pt) >= 0 ? cursors::Kind::SizeV : cursors::Kind::Arrow)); return; }
    if (m_drag == Drag::Seek) { App::get().engine().setPosition(std::clamp(m_from + (pt.x() - KEYS_W) / m_scale, m_from, m_to)); update(); return; }
    if (m_drag == Drag::Band) {
        const QRectF box = QRectF(m_press, pt).normalized();
        selection = m_bandStart;
        for (int i = 0; i < int(m_notes.size()); ++i) {
            const VoiceNote& n = m_notes[size_t(i)];
            const double x0 = xOf(tickOf(n.from));
            if (visible(n) && box.intersects(QRectF(x0, yOf(n.target) - m_keyH / 2, xOf(tickOf(n.to)) - x0, m_keyH))) selection.insert(i);
        }
        emit stateChanged();
        update();
        return;
    }
    if (m_grabbed < 0 || m_grabbed >= int(m_before.size())) return;
    double by = (m_press.y() - pt.y()) / m_keyH;
    if (std::abs(m_press.y() - pt.y()) < 3 && !m_changed) return;
    // The one that is held goes from key to key; the others keep their distance. Alt: in between too
    const float held = m_before[size_t(m_grabbed)].target;
    if (!(e->modifiers() & Qt::AltModifier)) by = std::round(held + by) - held;
    for (const int i : selection) m_notes[size_t(i)].target = std::clamp(m_before[size_t(i)].target + float(by), float(LOW), float(HIGH));
    m_changed = true;
    emit stateChanged();
    update();
}

void VoiceView::canvasRelease(QMouseEvent*) {
    const Drag was = std::exchange(m_drag, Drag::None);
    if (was == Drag::Move && m_changed && m_notes != m_before) store(QStringLiteral("Move notes of the voice"));
    m_changed = false;
    update();
}

void VoiceView::canvasDoubleClick(QMouseEvent* e) {
    const int i = noteAt(e->position());
    if (i < 0) return;
    selection = { i };
    toKeys(1);
}

void VoiceView::canvasContextMenu(const QPoint& contentPos, const QPoint& globalPos) {
    const int i = noteAt(contentPos);
    if (i < 0) return;
    if (!selection.count(i)) selection = { i };
    emit stateChanged();
    update();
    QMenu m;
    m.addAction(QStringLiteral("To the nearest key"), this, [this] { toKeys(1); });
    m.addAction(QStringLiteral("Without its vibrato"), this, [this] { setVibrato(0, true); });
    m.addAction(QStringLiteral("As it was sung"), this, &VoiceView::asSung)->setEnabled(moved());
    m.exec(globalPos);
}

QString VoiceView::canvasHint(const QPointF& pos, QRectF* part) const {
    if (m_drag != Drag::None) return {};
    if (pos.y() < scrollY + RULER_H) { *part = QRectF(scrollX, scrollY, width(), RULER_H); return QStringLiteral("Bars\nClick to play from here"); }
    const int i = pos.x() > scrollX + KEYS_W ? noteAt(pos) : -1;
    if (i < 0) return {};
    const VoiceNote& n = m_notes[size_t(i)];
    *part = QRectF(xOf(tickOf(n.from)), yOf(n.target) - m_keyH / 2, (tickOf(n.to) - tickOf(n.from)) * m_scale, m_keyH);
    return QStringLiteral("Note\nDrag it to another key (Alt: in between). Double-click: to the nearest key. Right-click: more");
}

void VoiceView::keyPressEvent(QKeyEvent* e) {
    if (e->matches(QKeySequence::SelectAll)) {
        selection.clear();
        for (const int i : chosen()) selection.insert(i);
        emit stateChanged();
        update();
    } else if ((e->key() == Qt::Key_Up || e->key() == Qt::Key_Down) && !selection.empty()) {
        transpose((e->key() == Qt::Key_Up ? 1 : -1) * (e->modifiers() & Qt::ShiftModifier ? 12 : 1));
    } else if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && !selection.empty()) {
        asSung();
    } else if (e->key() == Qt::Key_Escape && !selection.empty()) {
        selection.clear();
        emit stateChanged();
        update();
    } else {
        CanvasItem::keyPressEvent(e);
    }
}

} // namespace halfstar

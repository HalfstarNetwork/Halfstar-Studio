#include "PianoRollPanel.h"
#include "SequencerPanel.h"
#include "TrackActions.h"
#include <QPushButton>
#include "Icons.h"
#include "Theme.h"
#include "core/App.h"
#include "core/Extensions.h"
#include "widgets/Meter.h"

#include <QCheckBox>
#include <QFileDialog>
#include <QInputDialog>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <random>
#include <QComboBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QSettings>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace halfstar {

static bool isBlack(int key) { int k = key % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }
static std::vector<Note> s_clipboard;

// The clip edited by the piano roll (the selected note clip), its pattern and track
static Clip* currentClip() {
    auto& a = App::get();
    Clip* c = a.project().clip(a.selectedClip());
    return c && c->type == ClipType::Notes ? c : nullptr;
}
static Pattern* currentPattern() {
    Clip* c = currentClip();
    return c ? App::get().project().pattern(c->patternId) : nullptr;
}
static int currentTrack() {
    Clip* c = currentClip();
    return c ? c->track : App::get().selectedTrack();
}

// ===========================================================================
// Canvas
// ===========================================================================
PianoRollCanvas::PianoRollCanvas(PianoRollPanel* panel) : QWidget(panel), m_panel(panel) {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    auto& a = App::get();
    connect(&a, &App::projectChanged, this, [this] { updateGeometry(); update(); });
    connect(&a, &App::notesChanged, this, [this] { selection.clear(); updateGeometry(); update(); });
    connect(&a, &App::clipSelected, this, [this] { selection.clear(); update(); });
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    connect(&UiClock::instance(), &UiClock::tick, this, [this] { if (App::get().engine().isPlaying()) update(); });
}

QSize PianoRollCanvas::sizeHint() const {
    auto& a = App::get();
    auto g = a.project().lock();
    Pattern* p = currentPattern();
    int len = p ? p->length : TICKS_PER_BAR;
    if (p) for (auto& n : p->notes) len = std::max(len, n.start + n.length);
    len = std::max(len + TICKS_PER_BAR, 4 * TICKS_PER_BAR);
    const int viewW = parentWidget() ? parentWidget()->width() : 0;   // fill the view
    return { std::max(int(KEYS_W + len * pxPerTick) + 40, viewW), 128 * KEY_H };
}

void PianoRollCanvas::enterEvent(QEnterEvent* e) {
    QWidget::enterEvent(e);
    emit App::get().statusMessage(QStringLiteral("Click: add/move · Right edge: length · Right click: delete · Shift+drag: select · "
                                                 "Ctrl+C/V/D: copy/paste/duplicate · ↑↓: transpose · Double-click: slide"));
}

std::vector<Note>* PianoRollCanvas::notes() {
    auto& a = App::get();
    (void)a;
    Pattern* p = currentPattern();
    return p ? &p->notes : nullptr;
}

int PianoRollCanvas::noteAt(const QPointF& pt, bool* nearRight) const {
    auto* self = const_cast<PianoRollCanvas*>(this);
    auto* list = self->notes();
    if (!list) return -1;
    for (int i = int(list->size()) - 1; i >= 0; --i) {
        const Note& n = (*list)[size_t(i)];
        QRectF r(xOf(n.start), yOf(n.key), std::max(4.0, n.length * pxPerTick), KEY_H);
        if (r.contains(pt)) {
            if (nearRight) *nearRight = pt.x() > r.right() - std::min(8.0, r.width() / 3);
            return i;
        }
    }
    return -1;
}

void PianoRollCanvas::preview(int key, bool on) {
    auto& a = App::get();
    if (a.engine().isPlaying()) return;
    if (!on) {
        if (m_previewKey >= 0) a.engine().liveNote(currentTrack(), m_previewKey, 0, false);
        m_previewKey = -1;
        return;
    }
    if (m_previewKey == key) return;
    if (!QSettings().value("pianoroll/audition", true).toBool()) return;
    if (m_previewKey >= 0) a.engine().liveNote(currentTrack(), m_previewKey, 0, false);
    a.engine().liveNote(currentTrack(), key, 0.8f, true);
    m_previewKey = key;
}

void PianoRollCanvas::paintEvent(QPaintEvent* ev) {
    const auto& t = Theme::c();
    auto& a = App::get();
    QPainter p(this);
    const QRect vis = ev->rect();
    auto g = a.project().lock();
    const Project& pr = a.project();
    Pattern* pat = currentPattern();
    const Track* ch = pr.track(currentTrack());
    const int patLen = pat ? pat->length : TICKS_PER_BAR;

    // Background: key rows (scale highlighted)
    for (int key = 0; key < 128; ++key) {
        QRectF r(KEYS_W, yOf(key), width() - KEYS_W, KEY_H);
        if (!r.intersects(vis)) continue;
        QColor c = isBlack(key) ? (t.dark ? t.panel.darker(112) : t.panelAlt) : t.panel;
        if (pr.scale != ScaleType::None && noteInScale(key, pr.scaleRoot, pr.scale))
            c = t.dark ? c.lighter(112) : c.darker(103);
        p.fillRect(r, c);
        if (key % 12 == 0) { p.setPen(t.gridMajor); p.drawLine(QPointF(KEYS_W, r.bottom()), QPointF(width(), r.bottom())); }
    }
    // Vertical grid
    const int snap = std::max(1, m_panel->snapTicks());
    for (int tick = 0; xOf(tick) < width(); tick += std::min(snap, TICKS_PER_STEP)) {
        double x = xOf(tick);
        if (x < vis.left() - 2 || x > vis.right() + 2) continue;
        QColor c = tick % TICKS_PER_BAR == 0 ? t.gridMajor.lighter(130) : tick % PPQ == 0 ? t.gridMajor : t.gridMinor;
        p.setPen(c);
        p.drawLine(QPointF(x, vis.top()), QPointF(x, vis.bottom()));
    }
    // End of the pattern
    p.fillRect(QRectF(xOf(patLen), vis.top(), width() - xOf(patLen), vis.height()), QColor(0, 0, 0, t.dark ? 70 : 25));

    // Notes of the channel
    if (pat && ch) {
        p.setRenderHint(QPainter::Antialiasing);
        const QColor col = ch->color.isValid() ? ch->color : t.accent;
        const auto* it = &pat->notes;
        {
            QFont f = p.font(); f.setPointSizeF(7.5); p.setFont(f);
            for (size_t i = 0; i < (*it).size(); ++i) {
                const Note& n = (*it)[i];
                QRectF r(xOf(n.start) + 0.5, yOf(n.key) + 0.5, std::max(4.0, n.length * pxPerTick) - 1, KEY_H - 1);
                const bool sel = selection.count(int(i));
                QColor c = col;
                c.setAlphaF(0.55 + 0.45 * n.velocity);
                p.setPen(sel ? QPen(t.text, 1.2) : QPen(col.darker(150), 1));
                p.setBrush(c);
                p.drawRoundedRect(r, 2, 2);
                if (n.slide) {
                    p.setPen(QPen(t.window, 1.5));
                    p.drawLine(QPointF(r.left() + 3, r.bottom() - 3), QPointF(r.left() + 10, r.top() + 3));
                }
                if (r.width() > 30) {
                    p.setPen(t.window);
                    QString lab = noteName(n.key) + (n.roll > 1 ? QStringLiteral(" x%1").arg(n.roll) : QString());
                    p.drawText(r.adjusted(n.slide ? 13 : 4, 0, -2, 0), Qt::AlignVCenter | Qt::AlignLeft, lab);
                }
            }
        }
        p.setRenderHint(QPainter::Antialiasing, false);
    }

    // Rubber-band selection
    if (m_drag == Drag::Select) {
        p.setPen(QPen(t.accent, 1, Qt::DashLine));
        p.setBrush(QColor(t.accent.red(), t.accent.green(), t.accent.blue(), 40));
        p.drawRect(QRectF(m_pressPos, m_curPos).normalized());
    }

    // Playhead
    // Playhead, when it is inside the clip
    Clip* clip = currentClip();
    const double pos = a.engine().positionTicks();
    if (a.engine().isPlaying() && clip && pos >= clip->start && pos < clip->start + clip->length) {
        double x = xOf(int(pos - clip->start + clip->offset) % std::max(1, patLen));
        p.setPen(QPen(t.accent, 2));
        p.drawLine(QPointF(x, vis.top()), QPointF(x, vis.bottom()));
    }

    // Keyboard pinned to the left
    const int kx = scrollX;
    for (int key = 0; key < 128; ++key) {
        QRectF r(kx, yOf(key), KEYS_W, KEY_H);
        if (!r.intersects(vis)) continue;
        const bool black = isBlack(key);
        const bool inScale = pr.scale != ScaleType::None && noteInScale(key, pr.scaleRoot, pr.scale);
        const QColor ivory = t.dark ? QColor(0xe4, 0xe5, 0xe9) : QColor(0xff, 0xff, 0xff);
        const QColor ebony = t.dark ? QColor(0x1d, 0x1e, 0x21) : QColor(0x2c, 0x2d, 0x31);
        const QColor seam = t.dark ? QColor(0xa8, 0xaa, 0xb2) : QColor(0xc9, 0xcc, 0xd3);
        // white keys fill the whole width, black keys cover 62% of it
        p.fillRect(r, ivory);
        if (black) {
            const QRectF bk(kx, r.top(), KEYS_W * 0.62, KEY_H);
            p.fillRect(bk, ebony);
            p.setPen(seam);
            p.drawLine(QPointF(kx + KEYS_W * 0.62, r.center().y()), QPointF(kx + KEYS_W, r.center().y()));
        }
        const int k = key % 12;
        if (k == 0 || k == 5) {   // seams below C and F (between B|C and E|F)
            p.setPen(seam);
            p.drawLine(QPointF(kx, r.bottom()), QPointF(kx + KEYS_W, r.bottom()));
        }
        if (inScale) p.fillRect(QRectF(kx + KEYS_W - 3, r.top() + 1, 3, KEY_H - 1), QColor(t.accent.red(), t.accent.green(), t.accent.blue(), 170));
        if (key == m_previewKey) p.fillRect(black ? QRectF(kx, r.top(), KEYS_W * 0.62, KEY_H) : r, QColor(t.accent.red(), t.accent.green(), t.accent.blue(), 150));
        if (k == 0) {
            p.setPen(QColor(0x6c, 0x70, 0x7e));
            QFont f = p.font(); f.setPointSizeF(7); f.setBold(false); p.setFont(f);
            p.drawText(r.adjusted(0, 0, -6, 0), Qt::AlignVCenter | Qt::AlignRight, noteName(key));
        }
    }
    p.setPen(t.border);
    p.drawLine(QPointF(kx + KEYS_W, vis.top()), QPointF(kx + KEYS_W, vis.bottom()));

    if (!ch) {
        p.setPen(t.textDim);
        p.drawText(rect().adjusted(KEYS_W, 0, 0, 0), Qt::AlignCenter, QStringLiteral("Select an instrument in the Sequencer"));
    }
}

void PianoRollCanvas::mousePressEvent(QMouseEvent* e) {
    setFocus();
    auto& a = App::get();
    const QPointF pt = e->position();
    m_pressPos = m_curPos = pt;
    m_changed = false;

    // Click on the keyboard: preview
    if (pt.x() < scrollX + KEYS_W) {
        m_drag = Drag::Keyboard;
        preview(keyAt(pt.y()), true);
        update();
        return;
    }
    auto g = a.project().lock();
    auto* list = notes();
    if (!list) return;
    bool nearRight = false;
    int idx = noteAt(pt, &nearRight);

    if (e->button() == Qt::RightButton) {
        m_drag = Drag::Erase;
        if (idx >= 0) {
            list->erase(list->begin() + idx);
            selection.clear();
            m_changed = true;
        }
        update();
        return;
    }
    if (e->button() != Qt::LeftButton) return;

    if (idx < 0 && (e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier))) {
        m_drag = Drag::Select;
        if (!(e->modifiers() & Qt::ControlModifier)) selection.clear();
        update();
        return;
    }
    if (idx < 0) {
        // New note
        Note n;
        n.start = std::max(0, (tickAt(pt.x()) / m_panel->snapTicks()) * m_panel->snapTicks());
        n.key = m_panel->snapKey(keyAt(pt.y()));
        n.length = m_panel->lastLength;
        n.slide = m_panel->slideMode();
        list->push_back(n);
        idx = int(list->size()) - 1;
        selection = { idx };
        // Chord mode: add the rest of the chord on top of the clicked note
        // Chord mode (Compose Tools plugin)
        const int chord = m_panel->chordMode();
        const auto& shapes = Extensions::get().chordShapes;
        if (chord >= 0 && chord < shapes.size()) {
            const auto keys = shapes[chord].keys(n.key, a.project().scaleRoot, a.project().scale);
            for (size_t k = 1; k < keys.size(); ++k) {
                Note c = n;
                c.key = std::clamp(keys[k], 0, 127);
                list->push_back(c);
                selection.insert(int(list->size()) - 1);
            }
        }
        m_changed = true;
    } else if (e->modifiers() & Qt::ControlModifier) {
        if (selection.count(idx)) selection.erase(idx); else selection.insert(idx);
    } else if (!selection.count(idx)) {
        selection = { idx };
    }
    const Note& n = (*list)[size_t(idx)];
    m_drag = nearRight ? Drag::Resize : Drag::Move;
    m_pressTick = tickAt(pt.x());
    m_pressKey = keyAt(pt.y());
    m_origNotes = *list;
    if (m_drag == Drag::Move) { m_panel->lastLength = n.length; }
    g.unlock();
    preview(n.key, true);
    update();
}

void PianoRollCanvas::mouseMoveEvent(QMouseEvent* e) {
    auto& a = App::get();
    const QPointF pt = e->position();
    m_curPos = pt;
    if (m_drag == Drag::None) {
        bool nearRight = false;
        auto g = a.project().lock();
        int idx = noteAt(pt, &nearRight);
        setCursor(idx >= 0 ? (nearRight ? Qt::SizeHorCursor : Qt::SizeAllCursor) : Qt::ArrowCursor);
        return;
    }
    if (m_drag == Drag::Keyboard) { preview(keyAt(pt.y()), true); update(); return; }
    if (m_drag == Drag::Select) {
        auto g = a.project().lock();
        auto* list = notes();
        if (!list) return;
        QRectF sel = QRectF(m_pressPos, m_curPos).normalized();
        selection.clear();
        for (size_t i = 0; i < list->size(); ++i) {
            const Note& n = (*list)[i];
            if (sel.intersects(QRectF(xOf(n.start), yOf(n.key), n.length * pxPerTick, KEY_H))) selection.insert(int(i));
        }
        update();
        return;
    }
    auto g = a.project().lock();
    auto* list = notes();
    if (!list) return;
    if (m_drag == Drag::Erase) {
        int idx = noteAt(pt);
        if (idx >= 0) { list->erase(list->begin() + idx); selection.clear(); m_changed = true; update(); }
        return;
    }
    if (m_origNotes.size() != list->size()) return;
    const int dt = tickAt(pt.x()) - m_pressTick;
    const int st = m_panel->snapTicks();
    const int dtSnapped = (dt / st) * st;
    if (m_drag == Drag::Move) {
        const int dk = keyAt(pt.y()) - m_pressKey;
        int minStart = INT_MAX;
        for (int i : selection) minStart = std::min(minStart, m_origNotes[size_t(i)].start);
        const int shift = std::max(-minStart, dtSnapped);
        int previewKey = -1;
        for (int i : selection) {
            Note n = m_origNotes[size_t(i)];
            n.start += shift;
            n.key = std::clamp(n.key + dk, 0, 127);
            if (selection.size() == 1) n.key = m_panel->snapKey(n.key);
            (*list)[size_t(i)] = n;
            previewKey = n.key;
        }
        m_changed = true;
        g.unlock();
        if (selection.size() == 1 && previewKey >= 0) preview(previewKey, true);
    } else if (m_drag == Drag::Resize) {
        for (int i : selection) {
            Note n = m_origNotes[size_t(i)];
            n.length = std::max(st, n.length + dtSnapped);
            (*list)[size_t(i)] = n;
            m_panel->lastLength = n.length;
        }
        m_changed = true;
    }
    update();
}

void PianoRollCanvas::mouseReleaseEvent(QMouseEvent*) {
    preview(0, false);
    if (m_changed) {
        App::get().commit(QStringLiteral("Piano roll"));
        emit App::get().notesChanged(0);
    }
    m_drag = Drag::None;
    m_changed = false;
    update();
}

void PianoRollCanvas::mouseDoubleClickEvent(QMouseEvent* e) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        auto* list = notes();
        int idx = list ? noteAt(e->position()) : -1;
        if (idx < 0) return;
        (*list)[size_t(idx)].slide = !(*list)[size_t(idx)].slide;
    }
    a.commit(QStringLiteral("Slide"));
    update();
}

void PianoRollCanvas::keyPressEvent(QKeyEvent* e) {
    auto& a = App::get();
    bool changed = false;
    {
        auto g = a.project().lock();
        auto* list = notes();
        if (!list) { QWidget::keyPressEvent(e); return; }
        const bool ctrl = e->modifiers() & Qt::ControlModifier;
        if (ctrl && e->key() == Qt::Key_A) {
            selection.clear();
            for (size_t i = 0; i < list->size(); ++i) selection.insert(int(i));
        } else if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) {
            std::vector<Note> keep;
            for (size_t i = 0; i < list->size(); ++i) if (!selection.count(int(i))) keep.push_back((*list)[i]);
            changed = keep.size() != list->size();
            *list = keep;
            selection.clear();
        } else if (ctrl && e->key() == Qt::Key_C) {
            s_clipboard.clear();
            for (int i : selection) s_clipboard.push_back((*list)[size_t(i)]);
        } else if (ctrl && (e->key() == Qt::Key_V || e->key() == Qt::Key_D)) {
            std::vector<Note> src;
            if (e->key() == Qt::Key_D) for (int i : selection) src.push_back((*list)[size_t(i)]);
            else src = s_clipboard;
            if (!src.empty()) {
                int mn = INT_MAX, mx = 0;
                for (auto& n : src) { mn = std::min(mn, n.start); mx = std::max(mx, n.start + n.length); }
                int span = ((mx - mn + TICKS_PER_BAR / 4 - 1) / (TICKS_PER_BAR / 4)) * (TICKS_PER_BAR / 4);
                int offset = e->key() == Qt::Key_D ? span : (mx - mn > 0 ? span : 0);
                selection.clear();
                for (auto n : src) {
                    n.start += offset;
                    list->push_back(n);
                    selection.insert(int(list->size()) - 1);
                }
                changed = true;
            }
        } else if (!selection.empty() && (e->key() == Qt::Key_Up || e->key() == Qt::Key_Down)) {
            int d = (e->key() == Qt::Key_Up ? 1 : -1) * ((e->modifiers() & Qt::ShiftModifier) ? 12 : 1);
            for (int i : selection) (*list)[size_t(i)].key = std::clamp((*list)[size_t(i)].key + d, 0, 127);
            changed = true;
        } else if (!selection.empty() && (e->key() == Qt::Key_Left || e->key() == Qt::Key_Right)) {
            int d = (e->key() == Qt::Key_Right ? 1 : -1) * m_panel->snapTicks();
            for (int i : selection) (*list)[size_t(i)].start = std::max(0, (*list)[size_t(i)].start + d);
            changed = true;
        } else {
            g.unlock();
            QWidget::keyPressEvent(e);
            return;
        }
    }
    if (changed) { a.commit(QStringLiteral("Piano roll")); emit a.notesChanged(0); }
    update();
}

// ===========================================================================
// Velocity
// ===========================================================================
VelocityLane::VelocityLane(PianoRollCanvas* canvas) : QWidget(nullptr), m_canvas(canvas) {
    setFixedHeight(70);
    setToolTip(QStringLiteral("Note velocity: click or drag to adjust"));
    connect(&App::get(), &App::projectChanged, this, qOverload<>(&QWidget::update));
    connect(&App::get(), &App::notesChanged, this, qOverload<>(&QWidget::update));
    connect(&App::get(), &App::clipSelected, this, qOverload<>(&QWidget::update));
}

void VelocityLane::paintEvent(QPaintEvent*) {
    const auto& t = Theme::c();
    auto& a = App::get();
    QPainter p(this);
    p.fillRect(rect(), t.field);
    p.fillRect(QRect(0, 0, PianoRollCanvas::KEYS_W, height()), t.panel);
    p.setPen(t.border);
    p.drawLine(0, 0, width(), 0);
    p.drawLine(PianoRollCanvas::KEYS_W, 0, PianoRollCanvas::KEYS_W, height());
    p.setPen(t.textDim);
    QFont f = p.font(); f.setPointSizeF(7.5); p.setFont(f);
    p.drawText(QRect(4, 0, PianoRollCanvas::KEYS_W - 6, height()), Qt::AlignCenter | Qt::TextWordWrap, QStringLiteral("Velocity"));
    auto g = a.project().lock();
    Pattern* pat = currentPattern();
    const Track* ch = a.project().track(currentTrack());
    if (!pat || !ch) return;
    const auto* it = &pat->notes;
    p.setClipRect(QRect(PianoRollCanvas::KEYS_W, 0, width(), height()));
    for (size_t i = 0; i < (*it).size(); ++i) {
        const Note& n = (*it)[i];
        double x = m_canvas->xOf(n.start) - m_canvas->scrollX;
        int h = int(n.velocity * (height() - 8));
        QColor c = m_canvas->selection.count(int(i)) ? t.text : (ch->color.isValid() ? ch->color : t.accent);
        p.fillRect(QRectF(x, height() - h, 3, h), c);
        p.setBrush(c);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(x + 1.5, height() - h), 3.5, 3.5);
    }
}

void VelocityLane::edit(QPointF pt) {
    auto& a = App::get();
    auto g = a.project().lock();
    Pattern* pat = currentPattern();
    if (!pat) return;
    auto& list = pat->notes;
    float v = std::clamp(float(1.0 - pt.y() / (height() - 8)), 0.05f, 1.f);
    const double tickX = pt.x() + m_canvas->scrollX;
    for (size_t i = 0; i < list.size(); ++i) {
        double x = m_canvas->xOf(list[i].start);
        bool hit = std::abs(x - tickX) < 6;
        if (hit && (m_canvas->selection.empty() || m_canvas->selection.count(int(i)))) { list[i].velocity = v; m_changed = true; }
    }
    update();
    m_canvas->update();
}

void VelocityLane::mousePressEvent(QMouseEvent* e) { m_changed = false; edit(e->position()); }
void VelocityLane::mouseMoveEvent(QMouseEvent* e) { if (e->buttons() & Qt::LeftButton) edit(e->position()); }
void VelocityLane::mouseReleaseEvent(QMouseEvent*) { if (m_changed) App::get().commit(QStringLiteral("Velocity")); }

// ===========================================================================
// Panel
// ===========================================================================
PianoRollPanel::PianoRollPanel(QWidget* parent) : QWidget(parent) {
    auto& a = App::get();
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* barFrame = new QFrame(this);
    barFrame->setProperty("toolbar", true);
    auto* bar = new QHBoxLayout(barFrame);
    bar->setContentsMargins(10, 5, 8, 5);
    m_channelLabel = new QLabel(this);
    m_channelLabel->setProperty("title", true);
    bar->addWidget(m_channelLabel);
    bar->addSpacing(12);
    auto lab = [this](const QString& s) { auto* l = new QLabel(s, this); l->setProperty("dim", true); return l; };
    bar->addWidget(lab(QStringLiteral("Snap")));
    m_snap = new QComboBox(this);
    m_snap->addItem(QStringLiteral("1/4 (beat)"), PPQ);
    m_snap->addItem(QStringLiteral("1/8"), PPQ / 2);
    m_snap->addItem(QStringLiteral("1/16 (step)"), PPQ / 4);
    m_snap->addItem(QStringLiteral("1/32"), PPQ / 8);
    m_snap->addItem(QStringLiteral("1/8 triplet"), PPQ / 3);
    m_snap->addItem(QStringLiteral("1/16 triplet"), PPQ / 6);
    m_snap->addItem(QStringLiteral("1/32 triplet"), PPQ / 12);
    m_snap->addItem(QStringLiteral("Off"), 1);
    m_snap->setCurrentIndex(std::clamp(QSettings().value("pianoroll/snap", 2).toInt(), 0, m_snap->count() - 1));
    bar->addWidget(m_snap);
    bar->addSpacing(8);
    bar->addWidget(lab(QStringLiteral("Scale")));
    m_root = new QComboBox(this);
    for (int k = 0; k < 12; ++k) m_root->addItem(noteName(k).chopped(1), k);
    m_scale = new QComboBox(this);
    for (int s = 0; s < int(ScaleType::Count); ++s) m_scale->addItem(scaleName(ScaleType(s)), s);
    bar->addWidget(m_root);
    bar->addWidget(m_scale);
    m_lockScale = new QCheckBox(QStringLiteral("Snap to scale"), this);
    m_lockScale->setToolTip(QStringLiteral("New notes always land on notes of the scale"));
    bar->addWidget(m_lockScale);
    m_slide = new QCheckBox(QStringLiteral("Slide"), this);
    m_slide->setToolTip(QStringLiteral("New notes glide from the previous one (808). Double-click a note to toggle."));
    bar->addWidget(m_slide);
    bar->addSpacing(8);
    auto& ext = Extensions::get();
    m_chord = new QComboBox(this);
    m_chord->addItem(QStringLiteral("Off"), -1);
    for (int c = 0; c < ext.chordShapes.size(); ++c) m_chord->addItem(ext.chordShapes[c].name, c);
    m_chord->setToolTip(QStringLiteral("Each click places a whole chord. \"Scale\" chords always fit the project key."));
    if (!ext.chordShapes.isEmpty()) {
        bar->addWidget(lab(QStringLiteral("Chord")));
        bar->addWidget(m_chord);
    } else {
        m_chord->hide();
    }
    // Tools menu, filled by plugins (Compose Tools, MIDI...)
    auto* tools = new QToolButton(this);
    tools->setText(QStringLiteral("Tools"));
    tools->setPopupMode(QToolButton::InstantPopup);
    auto* tm = new QMenu(tools);
    QMap<QString, QMenu*> submenus;
    auto menuFor = [&](const QStringList& parts) {
        QMenu* m = tm;
        QString key;
        for (int i = 0; i + 1 < parts.size(); ++i) {
            key += QLatin1Char('/') + parts[i];
            if (!submenus.contains(key)) submenus[key] = m->addMenu(parts[i]);
            m = submenus[key];
        }
        return m;
    };
    for (const auto& tool : ext.noteTools) {
        if (tool.inSequencer) continue;
        const QStringList parts = tool.menuPath.split(QLatin1Char('/'));
        auto apply = tool.apply;
        const QString label = tool.label;
        menuFor(parts)->addAction(parts.last(), this, [this, apply, label] {
            static unsigned seed = 1;
            NoteToolContext ctx;
            ctx.gridTicks = snapTicks();
            ctx.seed = ++seed;
            {
                auto& a = App::get();
                auto g = a.project().lock();
                ctx.scaleRoot = a.project().scaleRoot;
                ctx.scale = a.project().scale;
            }
            editNotes(label, [apply, ctx](std::vector<Note>& n) { apply(n, ctx); });
        });
    }
    for (int f = 0; f < ext.noteFormats.size(); ++f) {
        if (f == 0 && !tm->isEmpty()) tm->addSeparator();
        const QString name = ext.noteFormats[f].name;
        tm->addAction(QStringLiteral("Import %1…").arg(name), this, [this, f] { importNotes(f); });
        tm->addAction(QStringLiteral("Export pattern as %1…").arg(name), this, [this, f] { exportNotes(f); });
    }
    tools->setMenu(tm);
    tools->setVisible(!tm->isEmpty());
    bar->addWidget(tools);
    bar->addStretch(1);
    auto* zoomOut = new QToolButton(this); zoomOut->setIcon(Icons::get(Icons::Id::ZoomOut)); zoomOut->setProperty("flat", true);
    auto* zoomIn = new QToolButton(this); zoomIn->setIcon(Icons::get(Icons::Id::ZoomIn)); zoomIn->setProperty("flat", true);
    zoomOut->setToolTip(QStringLiteral("Zoom out")); zoomIn->setToolTip(QStringLiteral("Zoom in"));
    bar->addWidget(zoomOut);
    bar->addWidget(zoomIn);
    root->addWidget(barFrame);

    m_scroll = new QScrollArea(this);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_canvas = new PianoRollCanvas(this);
    m_scroll->setWidget(m_canvas);
    m_scroll->setWidgetResizable(false);
    m_canvas->resize(m_canvas->sizeHint());
    root->addWidget(m_scroll, 1);
    m_velocity = new VelocityLane(m_canvas);
    root->addWidget(m_velocity);


    connect(m_scroll->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int v) {
        m_canvas->scrollX = v;
        m_canvas->update();
        m_velocity->update();
    });
    auto zoom = [this](double f) {
        m_canvas->pxPerTick = std::clamp(m_canvas->pxPerTick * f, 0.08, 4.0);
        m_canvas->resize(m_canvas->sizeHint());
        m_canvas->update();
        m_velocity->update();
    };
    connect(zoomIn, &QToolButton::clicked, this, [zoom] { zoom(1.4); });
    connect(zoomOut, &QToolButton::clicked, this, [zoom] { zoom(1 / 1.4); });
    connect(m_snap, &QComboBox::currentIndexChanged, m_canvas, qOverload<>(&QWidget::update));
    auto scaleChanged = [this] {
        auto& a = App::get();
        { auto g = a.project().lock(); a.project().scaleRoot = m_root->currentData().toInt(); a.project().scale = ScaleType(m_scale->currentData().toInt()); }
        m_canvas->update();
        a.commit(QStringLiteral("Scale"));
    };
    connect(m_root, &QComboBox::activated, this, scaleChanged);
    connect(m_scale, &QComboBox::activated, this, scaleChanged);
    connect(&a, &App::clipSelected, this, [this] { refreshHeader(); ensureVisibleKey(defaultKey(currentTrack())); });
    connect(&a, &App::projectChanged, this, [this] { refreshHeader(); m_canvas->resize(m_canvas->sizeHint()); });
    connect(&a, &App::trackSelected, this, [this](int trackId) {
        // Follow the selected track: show its clip on the loop section, or its first clip
        auto& a = App::get();
        int id = a.clipForSection(trackId, false);
        if (!id) {
            auto g = a.project().lock();
            for (auto& c : a.project().clips) if (c.type == ClipType::Notes && c.track == trackId) { id = c.id; break; }
        }
        if (id) a.selectClip(id);
        else { a.selectClip(0); refreshHeader(); m_canvas->update(); }
    });
    connect(&a, &App::notesChanged, this, [this] { m_canvas->resize(m_canvas->sizeHint()); });
    // Shown when there is no clip to edit
    m_empty = new QWidget(this);
    m_empty->setAttribute(Qt::WA_StyledBackground);
    m_empty->setAutoFillBackground(true);
    auto* el = new QVBoxLayout(m_empty);
    el->addStretch(1);
    auto* msg = new QLabel(QStringLiteral("No clip to edit.\nPick a clip in the Arrangement, or create one on the loop section."), m_empty);
    msg->setAlignment(Qt::AlignCenter);
    msg->setProperty("dim", true);
    el->addWidget(msg, 0, Qt::AlignHCenter);
    auto* create = new QPushButton(QStringLiteral("Create a clip"), m_empty);
    create->setProperty("primary", true);
    connect(create, &QPushButton::clicked, this, [] {
        auto& a = App::get();
        const int id = a.clipForSection(a.selectedTrack(), true);
        if (id) { a.selectClip(id); a.commit(QStringLiteral("New clip")); }
        else emit a.statusMessage(QStringLiteral("Select an instrument track first."));
    });
    el->addWidget(create, 0, Qt::AlignHCenter);
    el->addStretch(2);
    m_scroll->installEventFilter(this);
    refreshHeader();
    ensureVisibleKey(64);
}

bool PianoRollPanel::eventFilter(QObject* o, QEvent* e) {
    if (o == m_scroll && (e->type() == QEvent::Resize || e->type() == QEvent::Move)) {
        m_empty->setGeometry(m_scroll->geometry());
        m_canvas->resize(m_canvas->sizeHint());
    }
    return QWidget::eventFilter(o, e);
}

void PianoRollPanel::refreshHeader() {
    auto& a = App::get();
    auto g = a.project().lock();
    const Track* c = a.project().track(currentTrack());
    Clip* clip = currentClip();
    QString text = c ? c->name : QStringLiteral("No clip");
    if (clip) {
        text += QStringLiteral("  ·  bar %1").arg(clip->start / TICKS_PER_BAR + 1);
        const int links = a.project().linkedCount(clip->patternId);
        if (links > 1) text += QStringLiteral("  ·  linked ×%1").arg(links);
    }
    m_channelLabel->setText(text);
    m_empty->setVisible(!clip);
    QSignalBlocker b1(m_root), b2(m_scale);
    m_root->setCurrentIndex(a.project().scaleRoot);
    m_scale->setCurrentIndex(int(a.project().scale));
}

void PianoRollPanel::ensureVisibleKey(int key) {
    m_scroll->verticalScrollBar()->setValue(int(m_canvas->yOf(key) - m_scroll->viewport()->height() / 2));
}

int PianoRollPanel::chordMode() const { return m_chord->currentData().toInt(); }

void PianoRollPanel::editNotes(const QString& label, const std::function<void(std::vector<Note>&)>& fn) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Pattern* p = currentPattern();
        if (!p) return;
        auto& all = p->notes;
        std::vector<Note> picked, rest;
        const auto& sel = m_canvas->selection;
        for (size_t i = 0; i < all.size(); ++i) (sel.empty() || sel.count(int(i)) ? picked : rest).push_back(all[i]);
        fn(picked);
        m_canvas->selection.clear();
        all = rest;
        for (auto& n : picked) {
            all.push_back(n);
            if (!sel.empty()) m_canvas->selection.insert(int(all.size()) - 1);
        }
        // Grow the pattern if the edit produced notes beyond its end
        int end = 0;
        for (auto& n : all) end = std::max(end, n.start + n.length);
        while (p->length < end && p->length < 64 * TICKS_PER_BAR) p->length *= 2;
    }
    emit a.notesChanged(0);
    a.commit(label);
    m_canvas->update();
}

void PianoRollPanel::importNotes(int formatIndex) {
    const auto& fmt = Extensions::get().noteFormats[formatIndex];
    const QString title = QStringLiteral("Import %1").arg(fmt.name);
    const QString path = QFileDialog::getOpenFileName(this, title, QString(), fmt.filter);
    if (path.isEmpty()) return;
    std::vector<NoteTrack> tracks;
    double bpm = 0;
    QString err;
    if (!fmt.read(path, tracks, &bpm, &err)) { QMessageBox::warning(this, title, err); return; }
    if (tracks.empty()) { QMessageBox::information(this, title, QStringLiteral("This file contains no notes.")); return; }
    int pick = 0;
    if (tracks.size() > 1) {
        QStringList names;
        for (auto& t : tracks) names << QStringLiteral("%1 (%2 notes)").arg(t.name).arg(t.notes.size());
        bool ok = false;
        const QString chosen = QInputDialog::getItem(this, title, QStringLiteral("Track to import:"), names, 0, false, &ok);
        if (!ok) return;
        pick = int(names.indexOf(chosen));
    }
    const auto notes = tracks[size_t(pick)].notes;
    editNotes(title, [notes](std::vector<Note>& n) { n.insert(n.end(), notes.begin(), notes.end()); });
}

void PianoRollPanel::exportNotes(int formatIndex) {
    const auto& fmt = Extensions::get().noteFormats[formatIndex];
    const QString title = QStringLiteral("Export %1").arg(fmt.name);
    auto& a = App::get();
    std::vector<NoteTrack> tracks;
    double bpm;
    QString patternName;
    {
        auto g = a.project().lock();
        Pattern* p = currentPattern();
        if (!p) return;
        bpm = a.project().bpm;
        const Track* t = a.project().track(currentTrack());
        patternName = t ? t->name : QStringLiteral("Clip");
        if (!p->notes.empty()) tracks.push_back({ patternName, p->notes });
    }
    if (tracks.empty()) { QMessageBox::information(this, title, QStringLiteral("This clip has no notes yet.")); return; }
    const QString path = QFileDialog::getSaveFileName(this, title, patternName + QLatin1Char('.') + fmt.extension, fmt.filter);
    if (path.isEmpty()) return;
    QString err;
    if (!fmt.write(path, tracks, bpm, &err)) QMessageBox::warning(this, title, err);
    else emit a.statusMessage(QStringLiteral("Exported %1 tracks to %2").arg(tracks.size()).arg(QDir::toNativeSeparators(path)));
}

int PianoRollPanel::snapTicks() const { return std::max(1, m_snap->currentData().toInt()); }
int PianoRollPanel::snap(int tick) const { int s = snapTicks(); return (tick / s) * s; }
bool PianoRollPanel::slideMode() const { return m_slide->isChecked(); }

int PianoRollPanel::snapKey(int key) const {
    auto& p = App::get().project();
    if (!m_lockScale->isChecked() || p.scale == ScaleType::None) return key;
    for (int d = 0; d < 12; ++d) {
        if (noteInScale(key - d, p.scaleRoot, p.scale)) return key - d;
        if (noteInScale(key + d, p.scaleRoot, p.scale)) return key + d;
    }
    return key;
}

} // namespace halfstar

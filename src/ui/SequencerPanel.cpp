#include "SequencerPanel.h"
#include "BrowserPanel.h"
#include "Icons.h"
#include "Theme.h"
#include "TrackActions.h"
#include "core/App.h"
#include "widgets/Knob.h"
#include "widgets/Meter.h"

#include <QComboBox>
#include <QDragEnterEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace halfstar {

static const int kRolls[] = { 1, 2, 3, 4, 6, 8 };

// Pattern position (ticks) of a project tick inside a clip
static int localTick(const Clip& c, const Pattern& p, int tick) {
    const int plen = std::max(TICKS_PER_STEP, p.length);
    return ((tick - c.start + c.offset) % plen + plen) % plen;
}

// ===========================================================================
// Grid
// ===========================================================================
StepGrid::StepGrid(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setToolTip(QStringLiteral("Click: step on/off · Drag: paint · Right click: roll (x2, x3 triplet, x4…) · Wheel: velocity"));
    auto& a = App::get();
    connect(&a, &App::projectChanged, this, [this] { updateGeometry(); update(); });
    connect(&a, &App::notesChanged, this, qOverload<>(&QWidget::update));
    connect(&a, &App::trackSelected, this, qOverload<>(&QWidget::update));
    connect(&UiClock::instance(), &UiClock::tick, this, [this] { if (App::get().engine().isPlaying()) update(); });
}

void StepGrid::setTracks(const std::vector<int>& ids) {
    m_tracks = ids;
    updateGeometry();
    resize(sizeHint());
    update();
}

int StepGrid::steps() const {
    auto& p = App::get().project();
    return std::clamp((p.loopEnd - p.loopStart) / TICKS_PER_STEP, 16, 256);
}

QSize StepGrid::sizeHint() const {
    auto g = App::get().project().lock();
    return { int(stepX(steps())) + 12, RULER_H + int(m_tracks.size()) * ROW_H + 4 };
}

int StepGrid::stepAt(int x) const {
    const int n = steps();
    for (int s = 0; s < n; ++s)
        if (x >= stepX(s) - 2 && x < stepX(s) + STEP_W) return s;
    return -1;
}

int StepGrid::rowAt(int y) const {
    if (y < RULER_H) return -1;
    const int r = (y - RULER_H) / ROW_H;
    return r < int(m_tracks.size()) ? r : -1;
}

bool StepGrid::setStep(int row, int step, bool on) {
    if (row < 0 || step < 0) return false;
    auto& a = App::get();
    const int trackId = m_tracks[size_t(row)];
    int clipId = 0;
    {
        auto g = a.project().lock();
        Clip* c = a.project().noteClipAt(trackId, a.project().loopStart + step * TICKS_PER_STEP);
        clipId = c ? c->id : 0;
    }
    if (!clipId) {
        if (!on) return false;
        clipId = a.clipForSection(trackId, true); // a new clip over the loop section
    }
    auto g = a.project().lock();
    Clip* c = a.project().clip(clipId);
    Pattern* p = c ? a.project().pattern(c->patternId) : nullptr;
    if (!p) return false;
    const int tick = a.project().loopStart + step * TICKS_PER_STEP;
    if (tick < c->start || tick >= c->start + c->length) return false;
    const int local = localTick(*c, *p, tick);
    auto& notes = p->notes;
    auto it = std::find_if(notes.begin(), notes.end(), [&](const Note& n) { return n.start == local; });
    if (on && it == notes.end()) {
        Note n;
        n.start = local;
        n.length = TICKS_PER_STEP;
        n.key = defaultKey(trackId);
        notes.push_back(n);
        return true;
    }
    if (!on && it != notes.end()) {
        notes.erase(std::remove_if(notes.begin(), notes.end(), [&](const Note& n) { return n.start == local; }), notes.end());
        return true;
    }
    return false;
}

void StepGrid::paintEvent(QPaintEvent*) {
    const auto& t = Theme::c();
    auto& a = App::get();
    QPainter pa(this);
    pa.fillRect(rect(), t.panel);
    pa.setRenderHint(QPainter::Antialiasing);
    auto g = a.project().lock();
    Project& pr = a.project();
    const int n = steps();

    // Ruler: bar numbers of the loop section
    QFont f = font();
    f.setPointSizeF(8);
    pa.setFont(f);
    for (int s = 0; s < n; s += 4) {
        const int bar = (pr.loopStart + s * TICKS_PER_STEP) / TICKS_PER_BAR + 1;
        const int beat = s / 4 % 4 + 1;
        pa.setPen(beat == 1 ? t.text : t.textDim);
        pa.drawText(QRectF(stepX(s), 2, STEP_W * 4, RULER_H - 4), Qt::AlignLeft | Qt::AlignVCenter,
                    beat == 1 ? QString::number(bar) : QStringLiteral("%1.%2").arg(bar).arg(beat));
    }

    int playStep = -1;
    if (a.engine().isPlaying()) {
        const int pos = int(a.engine().positionTicks()) - pr.loopStart;
        if (pos >= 0 && pos < n * TICKS_PER_STEP) playStep = pos / TICKS_PER_STEP;
    }

    for (size_t row = 0; row < m_tracks.size(); ++row) {
        const Track* tr = pr.track(m_tracks[row]);
        if (!tr) continue;
        const qreal y = RULER_H + row * ROW_H;
        if (tr->id == a.selectedTrack()) pa.fillRect(QRectF(0, y, width(), ROW_H), t.panelAlt);
        const QColor col = tr->color.isValid() ? tr->color : t.accent;
        for (int s = 0; s < n; ++s) {
            const int tick = pr.loopStart + s * TICKS_PER_STEP;
            QRectF r(stepX(s), y + 4, STEP_W - 3, ROW_H - 8);
            const Clip* c = pr.noteClipAt(tr->id, tick);
            const Pattern* p = c ? pr.pattern(c->patternId) : nullptr;
            const Note* on = nullptr;
            if (p) {
                const int local = localTick(*c, *p, tick);
                for (auto& note : p->notes) if (note.start == local) { on = &note; break; }
            }
            pa.setPen(Qt::NoPen);
            if (on) {
                QColor cc = col;
                cc.setAlphaF(0.5 + 0.5 * on->velocity);
                pa.setBrush(cc);
            } else {
                QColor off = (s / 4) % 2 == 0 ? t.stepOffAlt : t.stepOff;
                if (!c) off.setAlphaF(0.55); // no clip there yet
                pa.setBrush(off);
            }
            pa.drawRoundedRect(r, 3, 3);
            if (s == playStep) {
                pa.setBrush(t.dark ? QColor(255, 255, 255, on ? 80 : 30) : QColor(0, 0, 0, on ? 40 : 20));
                pa.drawRoundedRect(r, 3, 3);
            }
            if (on && on->roll > 1) {
                pa.setBrush(QColor(0, 0, 0, 110));
                const qreal w = (r.width() - 4) / on->roll;
                for (int k = 0; k < on->roll; ++k)
                    pa.drawRect(QRectF(r.left() + 2 + k * w + 0.5, r.bottom() - 4, std::max(1.0, w - 1.5), 2));
            }
        }
        pa.setPen(QPen(t.border, 1));
        pa.drawLine(QPointF(0, y + ROW_H - 0.5), QPointF(width(), y + ROW_H - 0.5));
    }
}

void StepGrid::mousePressEvent(QMouseEvent* e) {
    const int row = rowAt(int(e->position().y()));
    const int s = stepAt(int(e->position().x()));
    if (row < 0) return;
    auto& a = App::get();
    a.selectTrack(m_tracks[size_t(row)]);
    if (s < 0) return;
    if (e->button() == Qt::RightButton) {
        bool changed = false;
        {
            auto g = a.project().lock();
            const int tick = a.project().loopStart + s * TICKS_PER_STEP;
            Clip* c = a.project().noteClipAt(m_tracks[size_t(row)], tick);
            Pattern* p = c ? a.project().pattern(c->patternId) : nullptr;
            if (!p) return;
            const int local = localTick(*c, *p, tick);
            for (auto& n : p->notes)
                if (n.start == local) {
                    int idx = 0;
                    for (int i = 0; i < 6; ++i) if (kRolls[i] == n.roll) idx = i;
                    n.roll = kRolls[(idx + 1) % 6];
                    changed = true;
                    break;
                }
        }
        if (changed) { update(); emit a.notesChanged(0); a.commit(QStringLiteral("Roll")); }
        return;
    }
    if (e->button() != Qt::LeftButton) return;
    bool isOn = false;
    {
        auto g = a.project().lock();
        const int tick = a.project().loopStart + s * TICKS_PER_STEP;
        Clip* c = a.project().noteClipAt(m_tracks[size_t(row)], tick);
        Pattern* p = c ? a.project().pattern(c->patternId) : nullptr;
        if (p) {
            const int local = localTick(*c, *p, tick);
            isOn = std::any_of(p->notes.begin(), p->notes.end(), [&](const Note& n) { return n.start == local; });
        }
    }
    m_paintRow = row;
    m_paintState = isOn ? 0 : 1;
    m_changed = setStep(row, s, m_paintState == 1);
    if (m_paintState == 1 && !a.engine().isPlaying()) {
        const int trackId = m_tracks[size_t(row)];
        const int key = defaultKey(trackId);
        a.engine().liveNote(trackId, key, 0.8f, true);
        a.engine().liveNote(trackId, key, 0.f, false);
    }
    update();
}

void StepGrid::mouseMoveEvent(QMouseEvent* e) {
    if (m_paintState < 0) return;
    m_changed |= setStep(m_paintRow, stepAt(int(e->position().x())), m_paintState == 1);
    update();
}

void StepGrid::mouseReleaseEvent(QMouseEvent*) {
    if (m_paintState >= 0 && m_changed) {
        emit App::get().notesChanged(0);
        App::get().commit(QStringLiteral("Sequencer"));
    }
    m_paintState = -1;
    m_paintRow = -1;
}

void StepGrid::wheelEvent(QWheelEvent* e) {
    const int row = rowAt(int(e->position().y()));
    const int s = stepAt(int(e->position().x()));
    if (row < 0 || s < 0) { e->ignore(); return; }
    auto& a = App::get();
    bool changed = false;
    {
        auto g = a.project().lock();
        const int tick = a.project().loopStart + s * TICKS_PER_STEP;
        Clip* c = a.project().noteClipAt(m_tracks[size_t(row)], tick);
        Pattern* p = c ? a.project().pattern(c->patternId) : nullptr;
        if (p) {
            const int local = localTick(*c, *p, tick);
            for (auto& n : p->notes)
                if (n.start == local) {
                    n.velocity = std::clamp(n.velocity + (e->angleDelta().y() > 0 ? 0.05f : -0.05f), 0.05f, 1.f);
                    changed = true;
                }
        }
    }
    if (changed) { update(); a.commit(QStringLiteral("Velocity")); e->accept(); }
    else e->ignore();
}

// ===========================================================================
// Track header (left column)
// ===========================================================================
namespace {
class TrackHeader : public QWidget {
public:
    TrackHeader(int trackId, QWidget* parent) : QWidget(parent), m_id(trackId) {
        setFixedHeight(StepGrid::ROW_H);
        setCursor(Qt::PointingHandCursor);
        setToolTip(QStringLiteral("Click: select · Double-click: open the instrument · Right click: options"));
        connect(&App::get(), &App::trackSelected, this, qOverload<>(&QWidget::update));
    }
protected:
    void paintEvent(QPaintEvent*) override {
        const auto& t = Theme::c();
        auto& a = App::get();
        QPainter p(this);
        QString name, kind;
        QColor col;
        {
            auto g = a.project().lock();
            const Track* tr = a.project().track(m_id);
            if (!tr) return;
            name = tr->name;
            kind = trackKindLabel(*tr);
            col = tr->color;
        }
        const bool sel = a.selectedTrack() == m_id;
        p.fillRect(rect(), sel ? t.panelAlt : t.panel);
        p.fillRect(QRect(0, 4, 3, height() - 8), col);
        p.setPen(t.text);
        QFont f = font();
        f.setWeight(sel ? QFont::DemiBold : QFont::Normal);
        p.setFont(f);
        const QRect textRect(36, 0, width() - 40, height());
        p.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText(name, Qt::ElideRight, textRect.width() - 56));
        f.setPointSizeF(7.5);
        f.setWeight(QFont::Normal);
        p.setFont(f);
        p.setPen(t.textDim);
        p.drawText(textRect.adjusted(0, 0, -4, 0), Qt::AlignVCenter | Qt::AlignRight, kind);
        p.setPen(QPen(t.border, 1));
        p.drawLine(QPointF(0, height() - 0.5), QPointF(width(), height() - 0.5));
    }
    void mousePressEvent(QMouseEvent* e) override {
        App::get().selectTrack(m_id);
        if (e->button() == Qt::RightButton) showTrackMenu(m_id, e->globalPosition().toPoint());
    }
    void mouseDoubleClickEvent(QMouseEvent*) override { App::get().openInstrument(m_id); }
private:
    int m_id;
};
} // namespace

// ===========================================================================
// Panel
// ===========================================================================
SequencerPanel::SequencerPanel(QWidget* parent) : QWidget(parent) {
    setAcceptDrops(true);
    auto& a = App::get();
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Toolbar: loop section, swing, add track
    auto* bar = new QFrame(this);
    bar->setProperty("toolbar", true);
    auto* head = new QHBoxLayout(bar);
    head->setContentsMargins(8, 5, 8, 5);
    head->setSpacing(6);
    auto* prev = new QToolButton(bar);
    prev->setIcon(Icons::get(Icons::Id::Left));
    prev->setProperty("flat", true);
    prev->setToolTip(QStringLiteral("Previous section"));
    auto* next = new QToolButton(bar);
    next->setIcon(Icons::get(Icons::Id::Right));
    next->setProperty("flat", true);
    next->setToolTip(QStringLiteral("Next section"));
    m_section = new QLabel(bar);
    m_section->setMinimumWidth(110);
    m_section->setAlignment(Qt::AlignCenter);
    m_section->setToolTip(QStringLiteral("The sequencer edits the loop section (the bracket in the Arrangement ruler)."));
    head->addWidget(prev);
    head->addWidget(m_section);
    head->addWidget(next);
    m_length = new QComboBox(bar);
    for (int bars : { 1, 2, 4, 8 }) m_length->addItem(bars == 1 ? QStringLiteral("1 bar") : QStringLiteral("%1 bars").arg(bars), bars);
    m_length->setToolTip(QStringLiteral("Length of the loop section"));
    head->addWidget(m_length);
    head->addSpacing(10);
    auto* swLab = new QLabel(QStringLiteral("Swing"), bar);
    swLab->setProperty("dim", true);
    head->addWidget(swLab);
    m_swing = new Knob(bar);
    ParamInfo sw; sw.name = "Swing"; sw.min = 0; sw.max = 1; sw.def = 0; sw.unit = "%";
    m_swing->setInfo(sw, QString());
    m_swing->setCompact(true);
    m_swing->setToolTip(QStringLiteral("Swing of the selected track's clip: delays the off-beat steps (groove)"));
    head->addWidget(m_swing);
    head->addStretch(1);
    auto* addBtn = new QToolButton(bar);
    addBtn->setText(QStringLiteral("Track"));
    addBtn->setIcon(Icons::get(Icons::Id::Plus));
    addBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    addBtn->setPopupMode(QToolButton::InstantPopup);
    auto* addMenu = new QMenu(addBtn);
    fillAddTrackMenu(addMenu);
    addBtn->setMenu(addMenu);
    head->addWidget(addBtn);
    root->addWidget(bar);

    // Rows: fixed headers on the left, the grid scrolls horizontally
    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* content = new QWidget;
    auto* cl = new QHBoxLayout(content);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(0);
    m_headers = new QWidget(content);
    m_headers->setFixedWidth(200);
    m_headersLayout = new QVBoxLayout(m_headers);
    m_headersLayout->setContentsMargins(0, StepGrid::RULER_H, 0, 0);
    m_headersLayout->setSpacing(0);
    cl->addWidget(m_headers, 0, Qt::AlignTop);
    auto* sep = new QFrame(content);
    sep->setFixedWidth(1);
    sep->setProperty("hline", true);
    sep->setStyleSheet(QString());
    cl->addWidget(sep);
    m_gridScroll = new QScrollArea(content);
    m_gridScroll->setFrameShape(QFrame::NoFrame);
    m_gridScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_gridScroll->setWidgetResizable(false);
    m_grid = new StepGrid;
    m_gridScroll->setWidget(m_grid);
    cl->addWidget(m_gridScroll, 1, Qt::AlignTop);
    m_scroll->setWidget(content);
    root->addWidget(m_scroll, 1);

    auto moveSection = [](int dir) {
        auto& a = App::get();
        {
            auto g = a.project().lock();
            const int len = a.project().loopEnd - a.project().loopStart;
            const int start = std::max(0, a.project().loopStart + dir * len);
            a.project().loopStart = start;
            a.project().loopEnd = start + len;
        }
        emit a.projectChanged();
    };
    connect(prev, &QToolButton::clicked, this, [moveSection] { moveSection(-1); });
    connect(next, &QToolButton::clicked, this, [moveSection] { moveSection(1); });
    connect(m_length, &QComboBox::activated, this, [this](int i) {
        auto& a = App::get();
        {
            auto g = a.project().lock();
            a.project().loopEnd = a.project().loopStart + m_length->itemData(i).toInt() * TICKS_PER_BAR;
        }
        emit a.projectChanged();
        a.commit(QStringLiteral("Loop section"));
    });
    connect(m_swing, &Knob::valueChanged, this, [](float v) {
        auto& a = App::get();
        auto g = a.project().lock();
        if (Clip* c = a.project().noteClipAt(a.selectedTrack(), a.project().loopStart))
            if (Pattern* p = a.project().pattern(c->patternId)) p->swing = v;
    });
    connect(m_swing, &Knob::editingFinished, this, [] { App::get().commit(QStringLiteral("Swing")); });

    connect(&a, &App::projectChanged, this, [this] {
        std::vector<int> ids;
        {
            auto& a = App::get();
            auto g = a.project().lock();
            for (auto& t : a.project().tracks) if (t.isInstrument()) ids.push_back(t.id);
        }
        if (ids != m_rowIds) rebuild();
        else { m_grid->setTracks(ids); for (auto* w : m_headers->findChildren<QWidget*>()) w->update(); }
        refreshSection();
    });
    connect(&a, &App::trackSelected, this, [this] { refreshSection(); });
    rebuild();
}

void SequencerPanel::refreshSection() {
    auto& a = App::get();
    auto g = a.project().lock();
    const auto& p = a.project();
    const int first = p.loopStart / TICKS_PER_BAR + 1;
    const int bars = std::max(1, (p.loopEnd - p.loopStart) / TICKS_PER_BAR);
    m_section->setText(bars == 1 ? QStringLiteral("Bar %1").arg(first) : QStringLiteral("Bars %1 – %2").arg(first).arg(first + bars - 1));
    QSignalBlocker b(m_length);
    const int idx = m_length->findData(bars);
    if (idx >= 0) m_length->setCurrentIndex(idx);
    float swing = 0;
    if (const Clip* c = a.project().noteClipAt(a.selectedTrack(), p.loopStart))
        if (const Pattern* pat = a.project().pattern(c->patternId)) swing = pat->swing;
    m_swing->setValue(swing);
}

QWidget* SequencerPanel::makeHeader(int trackId) {
    auto* row = new TrackHeader(trackId, m_headers);
    auto* l = new QHBoxLayout(row);
    l->setContentsMargins(8, 0, 0, 0);
    l->setSpacing(0);
    bool muted;
    { auto g = App::get().project().lock(); muted = App::get().project().track(trackId)->muted; }
    auto* mute = new QToolButton(row);
    mute->setCheckable(true);
    mute->setChecked(muted);
    mute->setIcon(Icons::get(Icons::Id::Mute));
    mute->setIconSize(QSize(13, 13));
    mute->setFixedSize(22, 22);
    mute->setProperty("flat", true);
    mute->setToolTip(QStringLiteral("Mute"));
    connect(mute, &QToolButton::toggled, row, [trackId](bool on) {
        auto& a = App::get();
        { auto g = a.project().lock(); if (auto* t = a.project().track(trackId)) t->muted = on; }
        emit a.projectChanged();
        a.commit(QStringLiteral("Mute"));
    });
    l->addWidget(mute, 0, Qt::AlignVCenter);
    l->addStretch(1);
    return row;
}

void SequencerPanel::rebuild() {
    while (QLayoutItem* it = m_headersLayout->takeAt(0)) {
        if (it->widget()) it->widget()->deleteLater();
        delete it;
    }
    m_rowIds.clear();
    {
        auto& a = App::get();
        auto g = a.project().lock();
        for (auto& t : a.project().tracks) if (t.isInstrument()) m_rowIds.push_back(t.id);
    }
    for (int id : m_rowIds) m_headersLayout->addWidget(makeHeader(id));
    if (m_rowIds.empty()) {
        auto* hint = new QLabel(QStringLiteral("No instrument yet.\nUse “+ Track”, or drop a sound here."), m_headers);
        hint->setProperty("dim", true);
        hint->setWordWrap(true);
        hint->setContentsMargins(10, 10, 10, 10);
        m_headersLayout->addWidget(hint);
    }
    m_headersLayout->addStretch(1);
    m_grid->setTracks(m_rowIds);
    m_gridScroll->setFixedHeight(m_grid->sizeHint().height() + m_gridScroll->horizontalScrollBar()->sizeHint().height());
    refreshSection();
}

void SequencerPanel::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls()) e->acceptProposedAction();
}

void SequencerPanel::dropEvent(QDropEvent* e) {
    for (const QUrl& u : e->mimeData()->urls()) {
        const QString p = u.toLocalFile();
        if (BrowserPanel::isAudio(p)) addTrack(TrackKind::Instrument, InstrumentType::Sampler, QFileInfo(p).completeBaseName(), p);
    }
}

} // namespace halfstar

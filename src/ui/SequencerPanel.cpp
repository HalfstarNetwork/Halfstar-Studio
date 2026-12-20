#include "SequencerPanel.h"
#include "BrowserPanel.h"
#include "Icons.h"
#include "Theme.h"
#include "core/App.h"
#include "widgets/Knob.h"
#include "widgets/Meter.h"

#include <QColorDialog>
#include <QComboBox>
#include <QDragEnterEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

namespace halfstar {

static constexpr int STEP_W = 24;
static constexpr int ROW_H = 30;
static const int kRolls[] = { 1, 2, 3, 4, 6, 8 };

// ---------------------------------------------------------------------------
// StepRow
// ---------------------------------------------------------------------------
StepRow::StepRow(int channelId, QWidget* parent) : QWidget(parent), m_channel(channelId) {
    setMinimumHeight(ROW_H);
    setMouseTracking(true);
    setToolTip(QStringLiteral("Clic : pas on/off · Clic droit : roll (x2, x3 triolet, x4…) · Molette : vélocité"));
    connect(&App::get(), &App::projectChanged, this, qOverload<>(&QWidget::update));
    connect(&App::get(), &App::patternChanged, this, [this] { updateGeometry(); update(); });
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    connect(&UiClock::instance(), &UiClock::tick, this, [this] { if (App::get().engine().isPlaying()) update(); });
}

QSize StepRow::sizeHint() const {
    auto& a = App::get();
    auto g = a.project().lock();
    Pattern* p = a.project().pattern(a.currentPattern());
    int steps = p ? p->lengthSteps : 16;
    return { steps * STEP_W + 8, ROW_H };
}

int StepRow::defaultKey(int channelId) {
    auto& p = App::get().project();
    const Channel* c = p.channel(channelId);
    if (!c) return 60;
    switch (c->type) {
    case InstrumentType::Sampler: return c->params.size() > size_t(SamplerP::RootKey) ? int(c->params[SamplerP::RootKey]) : 60;
    case InstrumentType::Bass808: return 24 + 12 + p.scaleRoot; // racine de la gamme, octave grave
    default: return 60 + p.scaleRoot - (p.scaleRoot > 6 ? 12 : 0);
    }
}

int StepRow::stepAt(int x) const { return x < 4 ? -1 : (x - 4) / STEP_W; }

void StepRow::setStep(int step, bool on) {
    auto& a = App::get();
    auto g = a.project().lock();
    Pattern* p = a.project().pattern(a.currentPattern());
    if (!p || step < 0 || step >= p->lengthSteps) return;
    auto& notes = p->notes[m_channel];
    const int tick = step * TICKS_PER_STEP;
    auto it = std::find_if(notes.begin(), notes.end(), [&](const Note& n) { return n.start == tick; });
    if (on && it == notes.end()) {
        Note n;
        n.start = tick;
        n.length = TICKS_PER_STEP;
        n.key = defaultKey(m_channel);
        notes.push_back(n);
        m_changed = true;
    } else if (!on && it != notes.end()) {
        notes.erase(std::remove_if(notes.begin(), notes.end(), [&](const Note& n) { return n.start == tick; }), notes.end());
        m_changed = true;
    }
}

void StepRow::paintEvent(QPaintEvent*) {
    const auto& t = Theme::c();
    auto& a = App::get();
    QPainter pa(this);
    pa.setRenderHint(QPainter::Antialiasing);
    auto g = a.project().lock();
    Pattern* p = a.project().pattern(a.currentPattern());
    const Channel* ch = a.project().channel(m_channel);
    if (!p || !ch) return;
    const auto it = p->notes.find(m_channel);
    const std::vector<Note> empty;
    const auto& notes = it != p->notes.end() ? it->second : empty;
    const QColor col = ch->color.isValid() ? ch->color : t.accent;

    // pas joué
    int playStep = -1;
    if (a.engine().isPlaying() && !a.project().songMode)
        playStep = int(a.engine().positionTicks()) / TICKS_PER_STEP;

    for (int s = 0; s < p->lengthSteps; ++s) {
        // petit espace supplémentaire entre chaque groupe de 4 pas (lecture des temps)
        QRectF r(4 + s * STEP_W + 1, 5, STEP_W - 3, ROW_H - 10);
        const bool strong = (s / 4) % 2 == 0;
        const Note* on = nullptr;
        for (auto& n : notes) if (n.start == s * TICKS_PER_STEP) { on = &n; break; }
        pa.setPen(Qt::NoPen);
        if (on) {
            QColor c = col;
            c.setAlphaF(0.55 + 0.45 * on->velocity);
            pa.setBrush(c);
        } else {
            pa.setBrush(strong ? t.stepOffAlt : t.stepOff);
        }
        pa.drawRoundedRect(r, 2.5, 2.5);
        if (on) {
            // liseré clair en haut pour un rendu net
            pa.setBrush(QColor(255, 255, 255, 40));
            pa.drawRoundedRect(QRectF(r.left(), r.top(), r.width(), 2), 1, 1);
        }
        if (s == playStep) {
            pa.setBrush(QColor(255, 255, 255, on ? 70 : 28));
            pa.drawRoundedRect(r, 2.5, 2.5);
        }
        if (on && on->roll > 1) {
            pa.setBrush(QColor(0, 0, 0, 120));
            const int n = on->roll;
            const qreal w = (r.width() - 4) / n;
            for (int k = 0; k < n; ++k)
                pa.drawRect(QRectF(r.left() + 2 + k * w + 0.5, r.bottom() - 4, std::max(1.0, w - 1.5), 2));
        }
    }
    // notes hors grille (posées au piano roll) : petits traits
    pa.setPen(QPen(t.text, 2));
    for (auto& n : notes) {
        if (n.start % TICKS_PER_STEP == 0) continue;
        qreal x = 4 + double(n.start) / TICKS_PER_STEP * STEP_W;
        pa.drawLine(QPointF(x, ROW_H - 6), QPointF(x + 4, ROW_H - 6));
    }
}

void StepRow::mousePressEvent(QMouseEvent* e) {
    const int s = stepAt(int(e->position().x()));
    if (s < 0) return;
    auto& a = App::get();
    if (e->button() == Qt::RightButton) {
        {
            auto g = a.project().lock();
            Pattern* p = a.project().pattern(a.currentPattern());
            if (!p) return;
            auto& notes = p->notes[m_channel];
            auto it = std::find_if(notes.begin(), notes.end(), [&](const Note& n) { return n.start == s * TICKS_PER_STEP; });
            if (it == notes.end()) return;
            int idx = 0;
            for (int i = 0; i < 6; ++i) if (kRolls[i] == it->roll) idx = i;
            it->roll = kRolls[(idx + 1) % 6];
        }
        update();
        a.commit(QStringLiteral("Roll"));
        return;
    }
    if (e->button() != Qt::LeftButton) return;
    bool isOn;
    {
        auto g = a.project().lock();
        Pattern* p = a.project().pattern(a.currentPattern());
        if (!p) return;
        auto& notes = p->notes[m_channel];
        isOn = std::any_of(notes.begin(), notes.end(), [&](const Note& n) { return n.start == s * TICKS_PER_STEP; });
    }
    m_paintState = isOn ? 0 : 1;
    m_changed = false;
    setStep(s, m_paintState == 1);
    if (m_paintState == 1 && !a.engine().isPlaying()) {
        int key = defaultKey(m_channel);
        a.engine().liveNote(m_channel, key, 0.8f, true);
        a.engine().liveNote(m_channel, key, 0.f, false);
    }
    update();
}

void StepRow::mouseMoveEvent(QMouseEvent* e) {
    if (m_paintState < 0) return;
    setStep(stepAt(int(e->position().x())), m_paintState == 1);
    update();
}

void StepRow::mouseReleaseEvent(QMouseEvent*) {
    if (m_paintState >= 0 && m_changed) App::get().commit(QStringLiteral("Séquenceur"));
    m_paintState = -1;
    emit App::get().patternChanged(App::get().currentPattern());
}

void StepRow::wheelEvent(QWheelEvent* e) {
    const int s = stepAt(int(e->position().x()));
    auto& a = App::get();
    bool changed = false;
    {
        auto g = a.project().lock();
        Pattern* p = a.project().pattern(a.currentPattern());
        if (!p) return;
        for (auto& n : p->notes[m_channel])
            if (n.start == s * TICKS_PER_STEP) {
                n.velocity = std::clamp(n.velocity + (e->angleDelta().y() > 0 ? 0.05f : -0.05f), 0.05f, 1.f);
                changed = true;
            }
    }
    if (changed) { update(); a.commit(QStringLiteral("Vélocité")); e->accept(); }
    else e->ignore();
}

// ---------------------------------------------------------------------------
// SequencerPanel
// ---------------------------------------------------------------------------
SequencerPanel::SequencerPanel(QWidget* parent) : QWidget(parent) {
    setAcceptDrops(true);
    auto& a = App::get();
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 8, 10, 8);
    root->setSpacing(8);

    // En-tête : pattern courant
    auto* head = new QHBoxLayout;
    head->setSpacing(6);
    m_name = new QLineEdit(this);
    m_name->setMaximumWidth(180);
    m_name->setToolTip(QStringLiteral("Nom du pattern"));
    head->addWidget(m_name);
    auto* newPat = new QPushButton(Icons::get(Icons::Id::Plus), QStringLiteral("Pattern"), this);
    newPat->setToolTip(QStringLiteral("Créer un nouveau pattern vide"));
    auto* dupPat = new QPushButton(Icons::get(Icons::Id::Copy), QStringLiteral("Dupliquer"), this);
    dupPat->setToolTip(QStringLiteral("Copier ce pattern (pour faire une variation)"));
    head->addWidget(newPat);
    head->addWidget(dupPat);
    head->addSpacing(12);
    auto* lenLab = new QLabel(QStringLiteral("Longueur"), this);
    lenLab->setProperty("dim", true);
    head->addWidget(lenLab);
    m_length = new QComboBox(this);
    m_length->addItem(QStringLiteral("1 mesure (16 pas)"), 16);
    m_length->addItem(QStringLiteral("2 mesures (32 pas)"), 32);
    m_length->addItem(QStringLiteral("4 mesures (64 pas)"), 64);
    m_length->addItem(QStringLiteral("8 mesures (128 pas)"), 128);
    head->addWidget(m_length);
    m_swing = new Knob(this);
    ParamInfo sw; sw.name = "Swing"; sw.min = 0; sw.max = 1; sw.def = 0; sw.unit = "%";
    m_swing->setInfo(sw, QStringLiteral("Swing"));
    m_swing->setCompact(true);
    m_swing->setToolTip(QStringLiteral("Swing : décale légèrement les contretemps (groove)"));
    auto* swLab = new QLabel(QStringLiteral("Swing"), this);
    swLab->setProperty("dim", true);
    head->addWidget(swLab);
    head->addWidget(m_swing);
    head->addStretch(1);
    auto* addBtn = new QToolButton(this);
    addBtn->setText(QStringLiteral("Instrument"));
    addBtn->setIcon(Icons::get(Icons::Id::Plus));
    addBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    addBtn->setIconSize(QSize(13, 13));
    addBtn->setPopupMode(QToolButton::InstantPopup);
    auto* addMenu = new QMenu(addBtn);
    auto addInst = [](InstrumentType t, const QString& name) {
        auto& a = App::get();
        int id;
        {
            auto g = a.project().lock();
            Channel& c = a.project().addChannel(t, name);
            if (t == InstrumentType::Synth) for (auto& [i, v] : synthPresets()[0].values) c.params[size_t(i)] = v;
            id = c.id;
        }
        a.notifyChanged(true);
        a.selectChannel(id);
        a.commit(QStringLiteral("Ajouter %1").arg(name));
    };
    addMenu->addAction(QStringLiteral("Sampler (glisse un son dessus)"), this, [addInst] { addInst(InstrumentType::Sampler, QStringLiteral("Sampler")); });
    addMenu->addAction(QStringLiteral("808"), this, [addInst] { addInst(InstrumentType::Bass808, QStringLiteral("808")); });
    addMenu->addAction(QStringLiteral("Synthé"), this, [addInst] { addInst(InstrumentType::Synth, QStringLiteral("Synthé")); });
    addMenu->addSeparator();
    addMenu->addAction(QStringLiteral("Plugin VST3… (onglet Plugins du Navigateur)"), this, [] {
        emit App::get().statusMessage(QStringLiteral("Ouvre l'onglet « Plugins » du Navigateur et double-clique sur un instrument."));
    });
    addBtn->setMenu(addMenu);
    head->addWidget(addBtn);
    root->addLayout(head);

    // Lignes
    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_rows = new QWidget;
    m_rowsLayout = new QVBoxLayout(m_rows);
    m_rowsLayout->setContentsMargins(0, 0, 0, 0);
    m_rowsLayout->setSpacing(2);
    m_scroll->setWidget(m_rows);
    root->addWidget(m_scroll, 1);

    connect(m_name, &QLineEdit::editingFinished, this, [this] {
        auto& a = App::get();
        { auto g = a.project().lock(); if (auto* p = a.project().pattern(a.currentPattern())) p->name = m_name->text(); }
        emit a.projectChanged();
        a.commit(QStringLiteral("Renommer le pattern"));
    });
    connect(newPat, &QPushButton::clicked, this, [] {
        auto& a = App::get();
        int id;
        { auto g = a.project().lock(); id = a.project().addPattern().id; }
        a.setCurrentPattern(id);
        emit a.projectChanged();
        a.commit(QStringLiteral("Nouveau pattern"));
    });
    connect(dupPat, &QPushButton::clicked, this, [] {
        auto& a = App::get();
        int id = 0;
        {
            auto g = a.project().lock();
            Pattern* src = a.project().pattern(a.currentPattern());
            if (!src) return;
            Pattern copy = *src;
            copy.id = a.project().newId();
            copy.name = src->name + QStringLiteral(" (copie)");
            copy.color = Project::paletteColor(int(a.project().patterns.size()) + 5);
            a.project().patterns.push_back(copy);
            id = copy.id;
        }
        a.setCurrentPattern(id);
        emit a.projectChanged();
        a.commit(QStringLiteral("Dupliquer le pattern"));
    });
    connect(m_length, &QComboBox::activated, this, [this](int i) {
        auto& a = App::get();
        { auto g = a.project().lock(); if (auto* p = a.project().pattern(a.currentPattern())) p->lengthSteps = m_length->itemData(i).toInt(); }
        emit a.patternChanged(a.currentPattern());
        emit a.projectChanged();
        a.commit(QStringLiteral("Longueur du pattern"));
    });
    connect(m_swing, &Knob::valueChanged, this, [](float v) {
        auto& a = App::get();
        auto g = a.project().lock();
        if (auto* p = a.project().pattern(a.currentPattern())) p->swing = v;
    });
    connect(m_swing, &Knob::editingFinished, this, [] { App::get().commit(QStringLiteral("Swing")); });

    connect(&a, &App::projectChanged, this, [this] {
        // Reconstruit les lignes seulement si la liste des canaux a changé
        auto& a = App::get();
        int n;
        { auto g = a.project().lock(); n = int(a.project().channels.size()); }
        if (n != m_rowsLayout->count() - 1) rebuild();
        else {
            for (auto* k : m_rows->findChildren<Knob*>()) k->refresh();
            refreshHeader();
        }
    });
    connect(&a, &App::patternChanged, this, [this] { refreshHeader(); m_rows->update(); });
    connect(&a, &App::channelSelected, this, [this] { rebuild(); });
    rebuild();
}

void SequencerPanel::refreshHeader() {
    auto& a = App::get();
    auto g = a.project().lock();
    Pattern* p = a.project().pattern(a.currentPattern());
    if (!p) return;
    if (!m_name->hasFocus()) m_name->setText(p->name);
    int idx = m_length->findData(p->lengthSteps);
    QSignalBlocker b(m_length);
    if (idx < 0) { m_length->addItem(QStringLiteral("%1 pas").arg(p->lengthSteps), p->lengthSteps); idx = m_length->count() - 1; }
    m_length->setCurrentIndex(idx);
    m_swing->setValue(p->swing);
}

QWidget* SequencerPanel::makeRow(int channelId) {
    auto& a = App::get();
    auto* row = new QWidget(m_rows);
    auto* l = new QHBoxLayout(row);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(3);
    QString name;
    QColor color;
    bool muted;
    int track;
    {
        auto g = a.project().lock();
        const Channel* c = a.project().channel(channelId);
        name = c->name; color = c->color; muted = c->muted; track = c->mixerTrack;
    }
    auto* mute = new QToolButton(row);
    mute->setCheckable(true);
    mute->setChecked(muted);
    mute->setIcon(Icons::get(Icons::Id::Mute));
    mute->setIconSize(QSize(13, 13));
    mute->setFixedSize(22, 22);
    mute->setProperty("flat", true);
    mute->setToolTip(QStringLiteral("Couper ce son"));
    connect(mute, &QToolButton::toggled, row, [channelId](bool on) {
        auto& a = App::get();
        { auto g = a.project().lock(); if (auto* c = a.project().channel(channelId)) c->muted = on; }
        a.commit(QStringLiteral("Muet"));
    });
    l->addWidget(mute);

    auto* btn = new QPushButton(name, row);
    btn->setFixedWidth(124);
    btn->setFixedHeight(24);
    btn->setCheckable(true);
    btn->setChecked(a.selectedChannel() == channelId);
    btn->setToolTip(QStringLiteral("Clic : réglages de l'instrument · Clic droit : options · Glisse un son ici pour le remplacer"));
    btn->setStyleSheet(QStringLiteral("QPushButton{border-left:3px solid %1;text-align:left;padding-left:8px;}"
                                      "QPushButton:checked{color:%2;}").arg(color.name(), Theme::c().text.name()));
    connect(btn, &QPushButton::clicked, row, [channelId] { App::get().selectChannel(channelId); });
    btn->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(btn, &QPushButton::customContextMenuRequested, row, [btn, channelId](const QPoint& pos) {
        auto& a = App::get();
        QMenu m;
        m.addAction(QStringLiteral("Renommer…"), [channelId] {
            auto& a = App::get();
            QString cur;
            { auto g = a.project().lock(); cur = a.project().channel(channelId)->name; }
            bool ok;
            QString n = QInputDialog::getText(nullptr, QStringLiteral("Renommer"), QStringLiteral("Nom :"), QLineEdit::Normal, cur, &ok);
            if (!ok || n.isEmpty()) return;
            { auto g = a.project().lock(); a.project().channel(channelId)->name = n; }
            emit a.projectChanged();
            a.commit(QStringLiteral("Renommer"));
            emit a.channelSelected(channelId);
        });
        m.addAction(QStringLiteral("Couleur…"), [channelId] {
            auto& a = App::get();
            QColor c = QColorDialog::getColor(Qt::white, nullptr, QStringLiteral("Couleur"));
            if (!c.isValid()) return;
            { auto g = a.project().lock(); a.project().channel(channelId)->color = c; }
            a.commit(QStringLiteral("Couleur"));
            emit a.channelSelected(channelId);
        });
        m.addAction(QStringLiteral("Vider ce pattern pour ce son"), [channelId] {
            auto& a = App::get();
            { auto g = a.project().lock(); if (auto* p = a.project().pattern(a.currentPattern())) p->notes.erase(channelId); }
            emit a.patternChanged(a.currentPattern());
            a.commit(QStringLiteral("Vider"));
        });
        m.addAction(QStringLiteral("Dupliquer"), [channelId] {
            auto& a = App::get();
            int id;
            {
                auto g = a.project().lock();
                Channel copy = *a.project().channel(channelId);
                copy.id = a.project().newId();
                copy.name += QStringLiteral(" 2");
                a.project().channels.push_back(copy);
                ++a.project().structureVersion;
                id = copy.id;
            }
            a.notifyChanged(true);
            a.selectChannel(id);
            a.commit(QStringLiteral("Dupliquer"));
        });
        m.addSeparator();
        m.addAction(QStringLiteral("Supprimer"), [channelId] {
            auto& a = App::get();
            { auto g = a.project().lock(); a.project().removeChannel(channelId); }
            a.notifyChanged(true);
            a.commit(QStringLiteral("Supprimer l'instrument"));
        });
        m.exec(btn->mapToGlobal(pos));
        (void)a;
    });
    l->addWidget(btn);

    auto* vol = new Knob(row);
    vol->setCompact(true);
    vol->bind(QStringLiteral("ch/%1/vol").arg(channelId), QStringLiteral("Volume"));
    vol->setColor(color);
    l->addWidget(vol);
    auto* pan = new Knob(row);
    pan->setCompact(true);
    pan->bind(QStringLiteral("ch/%1/pan").arg(channelId), QStringLiteral("Panoramique"));
    l->addWidget(pan);

    auto* trk = new QSpinBox(row);
    trk->setRange(0, AudioEngine::MAX_TRACKS - 1);
    trk->setValue(track);
    trk->setFixedSize(36, 24);
    trk->setAlignment(Qt::AlignCenter);
    trk->setToolTip(QStringLiteral("Piste de la Table de mixage (0 = Master)"));
    connect(trk, &QSpinBox::valueChanged, row, [channelId](int v) {
        auto& a = App::get();
        { auto g = a.project().lock(); if (auto* c = a.project().channel(channelId)) c->mixerTrack = std::min(v, int(a.project().mixer.size()) - 1); }
        a.commit(QStringLiteral("Routage"));
    });
    l->addWidget(trk);

    auto* steps = new StepRow(channelId, row);
    l->addWidget(steps, 1);
    return row;
}

void SequencerPanel::rebuild() {
    while (auto* item = m_rowsLayout->takeAt(0)) {
        if (auto* w = item->widget()) w->deleteLater();
        delete item;
    }
    std::vector<int> ids;
    {
        auto& a = App::get();
        auto g = a.project().lock();
        for (auto& c : a.project().channels) ids.push_back(c.id);
    }
    for (int id : ids) m_rowsLayout->addWidget(makeRow(id));
    m_rowsLayout->addStretch(1);
    refreshHeader();
}

void SequencerPanel::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls()) e->acceptProposedAction();
}

void SequencerPanel::dropEvent(QDropEvent* e) {
    for (const QUrl& u : e->mimeData()->urls()) {
        const QString path = u.toLocalFile();
        if (path.isEmpty()) continue;
        BrowserPanel::addSampleChannel(path);
    }
    e->acceptProposedAction();
}

} // namespace halfstar

#include "TransportBar.h"
#include "Theme.h"
#include "core/App.h"
#include "widgets/Meter.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QToolButton>

namespace halfstar {

static QToolButton* tbtn(const QString& text, const QString& tip, QWidget* parent, bool checkable = false) {
    auto* b = new QToolButton(parent);
    b->setText(text);
    b->setToolTip(tip);
    b->setCheckable(checkable);
    b->setMinimumSize(36, 30);
    b->setFocusPolicy(Qt::NoFocus);
    return b;
}

TransportBar::TransportBar(QWidget* parent) : QWidget(parent) {
    setObjectName("TransportBar");
    auto& app = App::get();
    auto* l = new QHBoxLayout(this);
    l->setContentsMargins(10, 6, 10, 6);
    l->setSpacing(6);

    m_logo = new QLabel(this);
    m_logo->setPixmap(QPixmap(":/icons/logo-blanc.png").scaledToHeight(26, Qt::SmoothTransformation));
    m_logo->setToolTip(QStringLiteral("Halfstar Studio"));
    l->addWidget(m_logo);
    l->addSpacing(14);

    m_play = tbtn(QStringLiteral("▶"), QStringLiteral("Lecture / Pause (Espace)"), this, true);
    m_stop = tbtn(QStringLiteral("■"), QStringLiteral("Stop — deux fois pour revenir au début"), this);
    m_rec = tbtn(QStringLiteral("●"), QStringLiteral("Armer l'enregistrement de la voix (piste « Voix »)"), this, true);
    m_rec->setObjectName("RecButton");
    l->addWidget(m_play);
    l->addWidget(m_stop);
    l->addWidget(m_rec);
    l->addSpacing(10);

    m_modePattern = tbtn(QStringLiteral("Pattern"), QStringLiteral("Jouer uniquement le pattern sélectionné, en boucle"), this, true);
    m_modeSong = tbtn(QStringLiteral("Morceau"), QStringLiteral("Jouer tout l'arrangement"), this, true);
    auto* grp = new QButtonGroup(this);
    grp->addButton(m_modePattern);
    grp->addButton(m_modeSong);
    l->addWidget(m_modePattern);
    l->addWidget(m_modeSong);

    m_patterns = new QComboBox(this);
    m_patterns->setMinimumWidth(150);
    m_patterns->setToolTip(QStringLiteral("Pattern en cours d'édition"));
    l->addWidget(m_patterns);
    l->addSpacing(10);

    auto* bpmLab = new QLabel(QStringLiteral("BPM"), this);
    bpmLab->setProperty("dim", true);
    l->addWidget(bpmLab);
    m_bpm = new QDoubleSpinBox(this);
    m_bpm->setRange(40, 300);
    m_bpm->setDecimals(1);
    m_bpm->setSingleStep(1);
    m_bpm->setMinimumWidth(70);
    m_bpm->setAlignment(Qt::AlignCenter);
    m_bpm->setToolTip(QStringLiteral("Tempo — trap/drill ≈ 140, boom bap ≈ 90, afro ≈ 105"));
    l->addWidget(m_bpm);
    m_metro = tbtn(QStringLiteral("Métronome"), QStringLiteral("Clic sur chaque temps"), this, true);
    l->addWidget(m_metro);
    l->addSpacing(10);

    m_position = new QLabel(this);
    m_position->setMinimumWidth(110);
    m_position->setAlignment(Qt::AlignCenter);
    QFont f = m_position->font();
    f.setFamily("Consolas");
    f.setStyleHint(QFont::Monospace);
    f.setPointSize(13);
    f.setBold(true);
    m_position->setFont(f);
    m_position->setToolTip(QStringLiteral("Position : mesure . temps . pas"));
    l->addWidget(m_position);

    l->addStretch(1);
    auto* master = new Meter(this, Qt::Horizontal);
    master->setFixedSize(160, 12);
    master->setToolTip(QStringLiteral("Niveau de sortie (Master)"));
    master->setSource([](int c) { return App::get().engine().trackPeak(0, c); });
    l->addWidget(master);

    // --- connexions ---
    connect(m_play, &QToolButton::clicked, this, [] { App::get().engine().togglePlay(); });
    connect(m_stop, &QToolButton::clicked, this, [] { App::get().engine().stop(); });
    connect(m_rec, &QToolButton::toggled, this, [](bool on) {
        auto& a = App::get();
        int lane = 2;
        {
            auto g = a.project().lock();
            for (int i = 0; i < int(a.project().lanes.size()); ++i)
                if (a.project().lanes[size_t(i)].name.contains(QStringLiteral("Voix"))) { lane = i; break; }
        }
        a.engine().setRecordArmed(on, lane);
        if (on && !a.engine().hasInput())
            emit a.statusMessage(QStringLiteral("Aucun micro détecté : branche un micro puis relance Halfstar Studio."));
        else if (on)
            emit a.statusMessage(QStringLiteral("Enregistrement armé : lance la lecture (mode Morceau) pour enregistrer sur la piste « Voix »."));
    });
    connect(m_modePattern, &QToolButton::clicked, this, [] {
        auto& a = App::get();
        { auto g = a.project().lock(); a.project().songMode = false; }
        a.engine().setPosition(0);
        emit a.projectChanged();
    });
    connect(m_modeSong, &QToolButton::clicked, this, [] {
        auto& a = App::get();
        { auto g = a.project().lock(); a.project().songMode = true; }
        a.engine().setPosition(0);
        emit a.projectChanged();
    });
    connect(m_patterns, &QComboBox::activated, this, [this](int i) {
        App::get().setCurrentPattern(m_patterns->itemData(i).toInt());
    });
    connect(m_bpm, &QDoubleSpinBox::editingFinished, this, [this] {
        auto& a = App::get();
        { auto g = a.project().lock(); a.project().bpm = m_bpm->value(); }
        a.notifyChanged(true); // ré-étire les boucles audio
        a.commit(QStringLiteral("Tempo"));
    });
    connect(m_metro, &QToolButton::toggled, this, [](bool on) { App::get().engine().setMetronome(on); });

    connect(&app, &App::projectChanged, this, &TransportBar::refresh);
    connect(&app, &App::patternChanged, this, &TransportBar::refresh);
    connect(&app.engine(), &AudioEngine::transportChanged, this, &TransportBar::refresh);
    connect(&UiClock::instance(), &UiClock::tick, this, [this] {
        double t = App::get().engine().positionTicks();
        int bar = int(t) / TICKS_PER_BAR + 1;
        int beat = (int(t) % TICKS_PER_BAR) / PPQ + 1;
        int step = (int(t) % PPQ) / TICKS_PER_STEP + 1;
        m_position->setText(QStringLiteral("%1 . %2 . %3").arg(bar, 3, 10, QChar(' ')).arg(beat).arg(step));
        bool playing = App::get().engine().isPlaying();
        if (m_play->isChecked() != playing) m_play->setChecked(playing);
    });
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        m_logo->setPixmap(QPixmap(Theme::c().dark ? ":/icons/logo-blanc.png" : ":/icons/logo-noir.png")
                              .scaledToHeight(26, Qt::SmoothTransformation));
    });
    refresh();
}

void TransportBar::rebuildPatterns() {
    auto& a = App::get();
    QSignalBlocker b(m_patterns);
    m_patterns->clear();
    auto g = a.project().lock();
    for (auto& p : a.project().patterns) {
        QPixmap px(10, 10);
        px.fill(p.color);
        m_patterns->addItem(QIcon(px), p.name, p.id);
        if (p.id == a.currentPattern()) m_patterns->setCurrentIndex(m_patterns->count() - 1);
    }
}

void TransportBar::refresh() {
    auto& a = App::get();
    rebuildPatterns();
    bool song;
    double bpm;
    { auto g = a.project().lock(); song = a.project().songMode; bpm = a.project().bpm; }
    m_modeSong->setChecked(song);
    m_modePattern->setChecked(!song);
    if (!m_bpm->hasFocus()) { QSignalBlocker b(m_bpm); m_bpm->setValue(bpm); }
    m_play->setChecked(a.engine().isPlaying());
    m_rec->setChecked(a.engine().recordArmed());
}

} // namespace halfstar

#include "TransportBar.h"
#include "Icons.h"
#include "Theme.h"
#include "core/App.h"
#include "widgets/Meter.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QToolButton>

namespace halfstar {

static QToolButton* iconBtn(Icons::Id icon, const QString& tip, QWidget* parent, bool checkable = false) {
    auto* b = new QToolButton(parent);
    b->setIcon(Icons::get(icon));
    b->setIconSize(QSize(16, 16));
    b->setToolTip(tip);
    b->setCheckable(checkable);
    b->setFixedSize(30, 28);
    b->setProperty("flat", true);
    b->setFocusPolicy(Qt::NoFocus);
    return b;
}

static QToolButton* segment(Icons::Id icon, const QString& text, const QString& tip, QWidget* parent) {
    auto* b = new QToolButton(parent);
    b->setIcon(Icons::get(icon));
    b->setText(text);
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->setToolTip(tip);
    b->setCheckable(true);
    b->setFixedHeight(28);
    b->setMinimumWidth(108);
    b->setIconSize(QSize(14, 14));
    b->setFocusPolicy(Qt::NoFocus);
    return b;
}

static QWidget* vline(QWidget* parent) {
    auto* f = new QFrame(parent);
    f->setFrameShape(QFrame::VLine);
    f->setFixedWidth(1);
    f->setFixedHeight(20);
    f->setStyleSheet(QStringLiteral("background:%1;border:none;").arg(Theme::c().border.name()));
    return f;
}

TransportBar::TransportBar(QWidget* parent) : QWidget(parent) {
    setObjectName("TransportBar");
    auto& app = App::get();
    auto* l = new QHBoxLayout(this);
    l->setContentsMargins(12, 6, 12, 6);
    l->setSpacing(4);

    m_logo = new QLabel(this);
    m_logo->setPixmap(QPixmap(":/icons/logo-light.png").scaledToHeight(30, Qt::SmoothTransformation));
    m_logo->setToolTip(QStringLiteral("Halfstar Studio"));
    l->addWidget(m_logo);
    l->addSpacing(16);
    l->addWidget(vline(this));
    l->addSpacing(8);

    m_play = iconBtn(Icons::Id::Play, QStringLiteral("Lecture / Pause (Espace)"), this, true);
    m_stop = iconBtn(Icons::Id::Stop, QStringLiteral("Stop — deux fois pour revenir au début"), this);
    m_rec = iconBtn(Icons::Id::Record, QStringLiteral("Armer l'enregistrement de la voix (piste « Voix »)"), this, true);
    m_metro = iconBtn(Icons::Id::Metronome, QStringLiteral("Métronome"), this, true);
    l->addWidget(m_play);
    l->addWidget(m_stop);
    l->addWidget(m_rec);
    l->addWidget(m_metro);
    l->addSpacing(8);

    // Affichage de la position, façon écran
    m_position = new QLabel(this);
    m_position->setFixedSize(112, 28);
    m_position->setAlignment(Qt::AlignCenter);
    QFont f = m_position->font();
    f.setFamilies({ QStringLiteral("Cascadia Mono"), QStringLiteral("Consolas"), QStringLiteral("DejaVu Sans Mono") });
    f.setStyleHint(QFont::Monospace);
    f.setPointSizeF(11);
    m_position->setFont(f);
    m_position->setToolTip(QStringLiteral("Position : mesure . temps . pas"));
    l->addWidget(m_position);

    m_bpm = new QDoubleSpinBox(this);
    m_bpm->setRange(40, 300);
    m_bpm->setDecimals(1);
    m_bpm->setSingleStep(1);
    m_bpm->setFixedSize(84, 28);
    m_bpm->setSuffix(QStringLiteral(" BPM"));
    m_bpm->setAlignment(Qt::AlignCenter);
    m_bpm->setToolTip(QStringLiteral("Tempo — trap/drill ≈ 140, boom bap ≈ 90, afro ≈ 105"));
    l->addWidget(m_bpm);
    l->addSpacing(8);
    l->addWidget(vline(this));
    l->addSpacing(8);

    m_modePattern = segment(Icons::Id::Pattern, QStringLiteral("Pattern"), QStringLiteral("Jouer uniquement le pattern sélectionné, en boucle"), this);
    m_modeSong = segment(Icons::Id::Song, QStringLiteral("Morceau"), QStringLiteral("Jouer tout l'arrangement"), this);
    m_modePattern->setStyleSheet(QStringLiteral("QToolButton{border-top-right-radius:0;border-bottom-right-radius:0;}"));
    m_modeSong->setStyleSheet(QStringLiteral("QToolButton{border-top-left-radius:0;border-bottom-left-radius:0;margin-left:-1px;}"));
    auto* grp = new QButtonGroup(this);
    grp->addButton(m_modePattern);
    grp->addButton(m_modeSong);
    l->addWidget(m_modePattern);
    l->addWidget(m_modeSong);
    l->addSpacing(6);

    m_patterns = new QComboBox(this);
    m_patterns->setMinimumWidth(170);
    m_patterns->setFixedHeight(28);
    m_patterns->setToolTip(QStringLiteral("Pattern en cours d'édition"));
    l->addWidget(m_patterns);

    l->addStretch(1);
    auto* outLab = new QLabel(QStringLiteral("SORTIE"), this);
    outLab->setProperty("section", true);
    l->addWidget(outLab);
    auto* master = new Meter(this, Qt::Horizontal);
    master->setFixedSize(140, 8);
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
        m_position->setText(QStringLiteral("%1 . %2 . %3").arg(bar, 3, 10, QChar('0')).arg(beat).arg(step));
        bool playing = App::get().engine().isPlaying();
        if (m_play->isChecked() != playing) m_play->setChecked(playing);
    });
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        m_logo->setPixmap(QPixmap(Theme::c().dark ? ":/icons/logo-light.png" : ":/icons/logo-dark.png")
                              .scaledToHeight(30, Qt::SmoothTransformation));
        applyStyle();
    });
    applyStyle();
    refresh();
}

void TransportBar::applyStyle() {
    const auto& t = Theme::c();
    m_position->setStyleSheet(QStringLiteral("QLabel{background:%1;color:%2;border:1px solid %3;border-radius:4px;}")
                                  .arg((t.dark ? t.window.darker(130) : QColor("#ffffff")).name(), t.text.name(), t.border.name()));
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

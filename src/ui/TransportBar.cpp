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
#include <QPainterPath>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace halfstar {

namespace {

QToolButton* iconBtn(Icons::Id icon, const QString& tip, QWidget* parent, bool checkable = false, int size = 30) {
    auto* b = new QToolButton(parent);
    b->setIcon(Icons::get(icon));
    b->setIconSize(QSize(15, 15));
    b->setToolTip(tip);
    b->setCheckable(checkable);
    b->setFixedSize(size, size);
    b->setProperty("flat", true);
    b->setFocusPolicy(Qt::NoFocus);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

// Round play button: brand gradient while playing, soft surface otherwise
class PlayButton : public QToolButton {
public:
    explicit PlayButton(QWidget* p) : QToolButton(p) {
        setCheckable(true);
        setFixedSize(34, 34);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        const auto& t = Theme::c();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
        if (isChecked()) p.setBrush(Theme::brandGradient(r.left(), r.right()));
        else p.setBrush(underMouse() ? t.hover : t.raised);
        p.setPen(isChecked() ? Qt::NoPen : QPen(t.border, 1));
        p.drawEllipse(r);
        p.setPen(Qt::NoPen);
        p.setBrush(isChecked() ? QColor("#ffffff") : t.text);
        const QPointF c = r.center();
        if (isChecked()) {
            p.drawRoundedRect(QRectF(c.x() - 5, c.y() - 5.5, 3.6, 11), 1.2, 1.2);
            p.drawRoundedRect(QRectF(c.x() + 1.4, c.y() - 5.5, 3.6, 11), 1.2, 1.2);
        } else {
            QPainterPath tri;
            tri.moveTo(c.x() - 3.5, c.y() - 6.5);
            tri.lineTo(c.x() + 6.5, c.y());
            tri.lineTo(c.x() - 3.5, c.y() + 6.5);
            tri.closeSubpath();
            p.drawPath(tri);
        }
    }
};

QFrame* segmented(QWidget* parent, std::initializer_list<QToolButton*> buttons) {
    auto* f = new QFrame(parent);
    f->setProperty("segmented", true);
    auto* l = new QHBoxLayout(f);
    l->setContentsMargins(3, 3, 3, 3);
    l->setSpacing(2);
    for (auto* b : buttons) { b->setParent(f); l->addWidget(b); }
    return f;
}

} // namespace

TransportBar::TransportBar(QWidget* parent) : QWidget(parent) {
    setObjectName("TransportBar");
    setFixedHeight(60);
    auto& app = App::get();
    auto* l = new QHBoxLayout(this);
    l->setContentsMargins(14, 7, 14, 7);
    l->setSpacing(8);

    // Brand (click: project browser)
    auto* home = new QToolButton(this);
    home->setProperty("flat", true);
    home->setCursor(Qt::PointingHandCursor);
    home->setToolTip(QStringLiteral("Projects (Ctrl+Shift+O)"));
    home->setFocusPolicy(Qt::NoFocus);
    m_logo = new QLabel(home);
    m_logo->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto* hl = new QHBoxLayout(home);
    hl->setContentsMargins(6, 2, 6, 2);
    hl->addWidget(m_logo);
    home->setFixedHeight(46);
    home->setMinimumWidth(150);
    l->addWidget(home);
    l->addStretch(1);

    // Transport capsule: stop · play · record | position | time | tempo | metronome
    m_capsule = new QWidget(this);
    m_capsule->setObjectName("Capsule");
    auto* cl = new QHBoxLayout(m_capsule);
    cl->setContentsMargins(6, 3, 10, 3);
    cl->setSpacing(4);
    m_stop = iconBtn(Icons::Id::Stop, QStringLiteral("Stop — press twice to go back to the start"), m_capsule);
    m_play = new PlayButton(m_capsule);
    m_play->setToolTip(QStringLiteral("Play / Pause (Space)"));
    m_rec = iconBtn(Icons::Id::Record, QStringLiteral("Arm vocal recording (\"Vocals\" track)"), m_capsule, true);
    cl->addWidget(m_stop);
    cl->addWidget(m_play);
    cl->addWidget(m_rec);
    cl->addSpacing(10);
    auto addReadout = [&](QWidget* value, const QString& caption) {
        auto* box = new QWidget(m_capsule);
        auto* bl = new QVBoxLayout(box);
        bl->setContentsMargins(4, 0, 4, 0);
        bl->setSpacing(0);
        auto* cap = new QLabel(caption, box);
        cap->setProperty("section", true);
        cap->setAlignment(Qt::AlignCenter);
        bl->addWidget(value, 0, Qt::AlignCenter);
        bl->addWidget(cap);
        cl->addWidget(box);
    };
    m_position = new QLabel(m_capsule);
    m_position->setFont(Theme::monoFont(13, QFont::DemiBold));
    m_position->setMinimumWidth(96);
    m_position->setAlignment(Qt::AlignCenter);
    addReadout(m_position, QStringLiteral("BAR.BEAT.STEP"));
    m_time = new QLabel(m_capsule);
    m_time->setFont(Theme::monoFont(13, QFont::DemiBold));
    m_time->setMinimumWidth(56);
    m_time->setAlignment(Qt::AlignCenter);
    addReadout(m_time, QStringLiteral("TIME"));
    m_bpm = new QDoubleSpinBox(m_capsule);
    m_bpm->setRange(40, 300);
    m_bpm->setDecimals(1);
    m_bpm->setSingleStep(1);
    m_bpm->setFixedWidth(66);
    m_bpm->setAlignment(Qt::AlignCenter);
    m_bpm->setFont(Theme::monoFont(13, QFont::DemiBold));
    m_bpm->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_bpm->setFocusPolicy(Qt::ClickFocus);
    m_bpm->setToolTip(QStringLiteral("Tempo — scroll or type. Hip-hop ≈ 90, house ≈ 124, techno ≈ 130, trap ≈ 140, drum & bass ≈ 174"));
    m_bpm->setStyleSheet(QStringLiteral("QDoubleSpinBox{background:transparent;border:none;padding:0;min-height:0;}"));
    addReadout(m_bpm, QStringLiteral("BPM"));
    m_metro = iconBtn(Icons::Id::Metronome, QStringLiteral("Metronome"), m_capsule, true);
    cl->addWidget(m_metro);
    l->addWidget(m_capsule);
    l->addSpacing(8);

    // Mode switch + pattern
    m_modePattern = new QToolButton;
    m_modePattern->setText(QStringLiteral("Pattern"));
    m_modePattern->setCheckable(true);
    m_modePattern->setToolTip(QStringLiteral("Loop the selected pattern only"));
    m_modeSong = new QToolButton;
    m_modeSong->setText(QStringLiteral("Song"));
    m_modeSong->setCheckable(true);
    m_modeSong->setToolTip(QStringLiteral("Play the whole arrangement"));
    auto* grp = new QButtonGroup(this);
    grp->addButton(m_modePattern);
    grp->addButton(m_modeSong);
    l->addWidget(segmented(this, { m_modePattern, m_modeSong }));
    m_patterns = new QComboBox(this);
    m_patterns->setMinimumWidth(150);
    m_patterns->setToolTip(QStringLiteral("Pattern being edited"));
    l->addWidget(m_patterns);
    l->addStretch(1);

    // Search, settings, output
    auto* search = new QPushButton(Icons::get(Icons::Id::Search), QStringLiteral("Search      Ctrl K"), this);
    search->setToolTip(QStringLiteral("Command palette: find any action (Ctrl+K)"));
    search->setFocusPolicy(Qt::NoFocus);
    search->setCursor(Qt::PointingHandCursor);
    search->setObjectName("SearchButton");
    l->addWidget(search);
    auto* gear = iconBtn(Icons::Id::Gear, QStringLiteral("Settings (Ctrl+,)"), this);
    l->addWidget(gear);
    auto* master = new Meter(this, Qt::Vertical);
    master->setFixedSize(10, 34);
    master->setToolTip(QStringLiteral("Output level"));
    master->setSource([](int c) { return App::get().engine().trackPeak(0, c); });
    l->addWidget(master);

    // --- connections ---
    connect(home, &QToolButton::clicked, this, &TransportBar::homeRequested);
    connect(search, &QPushButton::clicked, this, &TransportBar::searchRequested);
    connect(gear, &QToolButton::clicked, this, &TransportBar::settingsRequested);
    connect(m_play, &QToolButton::clicked, this, [] { App::get().engine().togglePlay(); });
    connect(m_stop, &QToolButton::clicked, this, [] { App::get().engine().stop(); });
    connect(m_rec, &QToolButton::toggled, this, [](bool on) {
        auto& a = App::get();
        int lane = 2;
        {
            auto g = a.project().lock();
            for (int i = 0; i < int(a.project().lanes.size()); ++i)
                if (a.project().lanes[size_t(i)].name.contains(QStringLiteral("Vocal"))) { lane = i; break; }
        }
        a.engine().setRecordArmed(on, lane);
        if (on && !a.engine().hasInput())
            emit a.statusMessage(QStringLiteral("No microphone found: plug one in and try again."));
        else if (on)
            emit a.statusMessage(QStringLiteral("Recording armed: start playback (Song mode) to record onto the \"Vocals\" track."));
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
        a.notifyChanged(true); // re-stretch audio loops
        a.commit(QStringLiteral("Tempo"));
    });
    connect(m_metro, &QToolButton::toggled, this, [](bool on) { App::get().engine().setMetronome(on); });

    connect(&app, &App::projectChanged, this, &TransportBar::refresh);
    connect(&app, &App::patternChanged, this, &TransportBar::refresh);
    connect(&app.engine(), &AudioEngine::transportChanged, this, &TransportBar::refresh);
    connect(&UiClock::instance(), &UiClock::tick, this, [this] {
        auto& a = App::get();
        double t = a.engine().positionTicks();
        int bar = int(t) / TICKS_PER_BAR + 1;
        int beat = (int(t) % TICKS_PER_BAR) / PPQ + 1;
        int step = (int(t) % PPQ) / TICKS_PER_STEP + 1;
        m_position->setText(QStringLiteral("%1.%2.%3").arg(bar, 3, 10, QChar('0')).arg(beat).arg(step));
        double secs = t / PPQ * 60.0 / std::max(1.0, a.project().bpm);
        m_time->setText(QStringLiteral("%1:%2").arg(int(secs) / 60).arg(int(secs) % 60, 2, 10, QChar('0')));
        bool playing = a.engine().isPlaying();
        if (m_play->isChecked() != playing) m_play->setChecked(playing);
    });
    connect(&Theme::instance(), &Theme::changed, this, &TransportBar::applyStyle);
    applyStyle();
    refresh();
}

void TransportBar::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), Theme::c().window);
}

void TransportBar::applyStyle() {
    const auto& t = Theme::c();
    m_logo->setPixmap(QPixmap(t.dark ? ":/icons/logo-light.png" : ":/icons/logo-dark.png")
                          .scaledToHeight(38, Qt::SmoothTransformation));
    m_capsule->setStyleSheet(QStringLiteral("#Capsule{background:%1;border:1px solid %2;border-radius:23px;}")
                                 .arg(t.field.name(), t.border.name()));
    m_capsule->setFixedHeight(46);
    if (auto* s = findChild<QPushButton*>("SearchButton"))
        s->setStyleSheet(QStringLiteral("QPushButton{border-radius:15px;padding:6px 16px;text-align:left;color:%1;background:%2;}"
                                        "QPushButton:hover{background:%3;}")
                             .arg(t.textDim.name(), t.field.name(), t.hover.name()));
    update();
}

void TransportBar::rebuildPatterns() {
    auto& a = App::get();
    QSignalBlocker b(m_patterns);
    m_patterns->clear();
    auto g = a.project().lock();
    for (auto& p : a.project().patterns) {
        QPixmap px(10, 10);
        px.fill(Qt::transparent);
        QPainter pp(&px);
        pp.setRenderHint(QPainter::Antialiasing);
        pp.setPen(Qt::NoPen);
        pp.setBrush(p.color);
        pp.drawEllipse(QRectF(1, 1, 8, 8));
        pp.end();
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

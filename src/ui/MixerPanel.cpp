#include "MixerPanel.h"
#include "Icons.h"
#include "Theme.h"
#include "core/App.h"
#include "TrackActions.h"
#include <QMap>
#include "core/PluginManager.h"
#include "vst/PluginHost.h"
#include "widgets/Knob.h"
#include "widgets/Meter.h"
#include "widgets/Fader.h"
#include <QPainter>
#include <cmath>
#include "widgets/ParamPanel.h"
#include "widgets/PresetBar.h"

#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QComboBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

namespace halfstar {

// Clickable strip (selects the track)
class StripFrame : public QFrame {
public:
    StripFrame(int track, QColor color, QWidget* parent) : QFrame(parent), m_track(track), m_color(color) {}
protected:
    void paintEvent(QPaintEvent*) override {
        const auto& t = Theme::c();
        QPainter p(this);
        const bool sel = App::get().selectedTrack() == m_track;
        p.fillRect(rect(), sel ? (t.dark ? t.panel.lighter(112) : QColor(0xe8, 0xeb, 0xf2)) : t.panel);
        p.fillRect(QRect(0, 0, width(), 4), m_color.isValid() ? m_color : t.textDim);
        if (sel) p.fillRect(QRect(0, height() - 2, width(), 2), t.accent);
    }
    void mousePressEvent(QMouseEvent* e) override {
        App::get().selectTrack(m_track);
        if (e->button() == Qt::RightButton) showTrackMenu(m_track, e->globalPosition().toPoint());
        QFrame::mousePressEvent(e);
    }
    void mouseDoubleClickEvent(QMouseEvent*) override {
        if (m_track == MASTER_ID) return;
        auto& a = App::get();
        QString cur;
        { auto g = a.project().lock(); cur = a.project().track(m_track)->name; }
        bool ok;
        QString n = QInputDialog::getText(this, QStringLiteral("Rename track"), QStringLiteral("Name:"), QLineEdit::Normal, cur, &ok);
        if (!ok || n.isEmpty()) return;
        { auto g = a.project().lock(); a.project().track(m_track)->name = n; }
        emit a.projectChanged();
        a.commit(QStringLiteral("Rename track"));
    }
private:
    int m_track;
    QColor m_color;
};

MixerPanel::MixerPanel(QWidget* parent) : QWidget(parent) {
    auto& a = App::get();
    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    auto* split = new QSplitter(Qt::Horizontal, this);
    root->addWidget(split);

    m_scroll = new QScrollArea(split);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setMinimumWidth(300);
    m_stripsHost = new QWidget;
    m_stripsHost->setObjectName("mixerStrips");
    m_stripsHost->setAttribute(Qt::WA_StyledBackground, true);
    m_strips = new QHBoxLayout(m_stripsHost);
    m_strips->setContentsMargins(0, 0, 1, 0);
    m_strips->setSpacing(1);
    m_scroll->setWidget(m_stripsHost);
    split->addWidget(m_scroll);

    // Effects of the selected track
    auto* fx = new QWidget(split);
    fx->setMinimumWidth(320);
    fx->setMaximumWidth(460);
    auto* fl = new QVBoxLayout(fx);
    fl->setContentsMargins(0, 0, 0, 0);
    fl->setSpacing(0);
    m_fxTitle = new QLabel(fx);
    m_fxTitle->setProperty("title", true);
    m_fxTitle->setContentsMargins(12, 8, 12, 8);
    fl->addWidget(m_fxTitle);
    // Routing: output and sends of the selected track
    m_routing = new QFrame(fx);
    m_routing->setProperty("card", true);
    m_routingLayout = new QVBoxLayout(m_routing);
    m_routingLayout->setContentsMargins(12, 8, 12, 10);
    m_routingLayout->setSpacing(6);
    fl->addWidget(m_routing);
    auto* row = new QHBoxLayout;
    row->setContentsMargins(8, 6, 8, 4);
    auto* add = new QToolButton(fx);
    add->setText(QStringLiteral("Effect"));
    add->setIcon(Icons::get(Icons::Id::Plus));
    add->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    add->setIconSize(QSize(13, 13));
    add->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu(add);
    for (int t = 0; t < int(EffectType::Count); ++t) {
        EffectType et = EffectType(t);
        if (et == EffectType::Vst3) continue;
        // Only the effects whose plugin is installed and enabled
        if (PluginManager::instance().nativeBundle(nativeProvides(et)).isEmpty()) continue;
        menu->addAction(effectName(et), this, [this, et] {
            auto& a = App::get();
            int uid = 0;
            {
                auto g = a.project().lock();
                auto& tr = (*a.project().track(a.selectedTrack()));
                if (tr.effects.size() >= MAX_EFFECTS_PER_TRACK) return;
                EffectSlot e;
                e.uid = uid = a.project().newId();
                e.type = et;
                e.params = defaultValues(effectParams(et));
                if (et == EffectType::PitchCorrect) {
                    // Start in the project's key
                    e.params[PitchP::Key] = float(a.project().scaleRoot);
                    switch (a.project().scale) {
                    case ScaleType::Major: e.params[PitchP::Scale] = 1; break;
                    case ScaleType::Minor: e.params[PitchP::Scale] = 2; break;
                    case ScaleType::HarmonicMinor: e.params[PitchP::Scale] = 3; break;
                    case ScaleType::MinorPentatonic: e.params[PitchP::Scale] = 5; break;
                    case ScaleType::Dorian: e.params[PitchP::Scale] = 6; break;
                    case ScaleType::Phrygian: e.params[PitchP::Scale] = 7; break;
                    default: e.params[PitchP::Scale] = 0; break;
                    }
                }
                tr.effects.push_back(e);
                ++a.project().structureVersion;
            }
            a.notifyChanged(true);
            a.commit(QStringLiteral("Add %1").arg(effectName(et)));
            rebuildEffects();
            showEffect(uid);
        });
    }
    menu->addSeparator();
    menu->addAction(QStringLiteral("VST3 plugin…"), this, [this] {
        auto& a = App::get();
        QStringList names;
        const auto list = PluginHost::scan();
        QList<PluginDescription> fxs;
        for (auto& d : list) if (!d.instrument) { fxs << d; names << d.name; }
        if (fxs.isEmpty()) {
            QMessageBox::information(this, QStringLiteral("VST3 plugins"),
                                     PluginHost::available() ? QStringLiteral("No VST3 effect found in:\n") + PluginHost::searchPaths().join("\n")
                                                             : QStringLiteral("VST3 support is not included in this build."));
            return;
        }
        bool ok;
        QString pick = QInputDialog::getItem(this, QStringLiteral("VST3 effect"), QStringLiteral("Plugin:"), names, 0, false, &ok);
        if (!ok) return;
        const auto& d = fxs[names.indexOf(pick)];
        int uid;
        {
            auto g = a.project().lock();
            EffectSlot e;
            e.uid = uid = a.project().newId();
            e.type = EffectType::Vst3;
            e.pluginPath = d.path;
            e.pluginName = d.name;
            (*a.project().track(a.selectedTrack())).effects.push_back(e);
            ++a.project().structureVersion;
        }
        a.notifyChanged(true);
        a.commit(QStringLiteral("Add %1").arg(d.name));
        rebuildEffects();
        showEffect(uid);
    });
    add->setMenu(menu);
    row->addWidget(add);
    auto* up = new QToolButton(fx); up->setIcon(Icons::get(Icons::Id::Up)); up->setToolTip(QStringLiteral("Move effect up"));
    auto* down = new QToolButton(fx); down->setIcon(Icons::get(Icons::Id::Down)); down->setToolTip(QStringLiteral("Move effect down"));
    auto* rem = new QToolButton(fx); rem->setIcon(Icons::get(Icons::Id::Trash)); rem->setToolTip(QStringLiteral("Remove effect"));
    for (auto* b : { up, down, rem }) b->setProperty("flat", true);
    row->addWidget(up);
    row->addWidget(down);
    row->addStretch(1);
    row->addWidget(rem);
    fl->addLayout(row);
    m_fxList = new QListWidget(fx);
    m_fxList->setMaximumHeight(170);
    m_fxList->setToolTip(QStringLiteral("Check/uncheck to enable/bypass an effect. Order matters: audio flows top to bottom."));
    fl->addWidget(m_fxList);
    auto* scroll = new QScrollArea(fx);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    m_fxEditorHost = new QWidget;
    m_fxEditorLayout = new QVBoxLayout(m_fxEditorHost);
    m_fxEditorLayout->setContentsMargins(12, 6, 12, 12);
    scroll->setWidget(m_fxEditorHost);
    fl->addWidget(scroll, 1);
    split->addWidget(fx);
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 0);
    split->setCollapsible(0, false);
    split->setSizes({ 1000, 380 });

    auto move = [this](int dir) {
        auto& a = App::get();
        int row = m_fxList->currentRow();
        {
            auto g = a.project().lock();
            auto& ef = (*a.project().track(a.selectedTrack())).effects;
            int to = row + dir;
            if (row < 0 || to < 0 || to >= int(ef.size())) return;
            std::swap(ef[size_t(row)], ef[size_t(to)]);
        }
        a.commit(QStringLiteral("Reorder effects"));
        rebuildEffects();
        m_fxList->setCurrentRow(row + dir);
    };
    connect(up, &QToolButton::clicked, this, [move] { move(-1); });
    connect(down, &QToolButton::clicked, this, [move] { move(1); });
    connect(rem, &QToolButton::clicked, this, [this] {
        auto& a = App::get();
        int row = m_fxList->currentRow();
        {
            auto g = a.project().lock();
            auto& ef = (*a.project().track(a.selectedTrack())).effects;
            if (row < 0 || row >= int(ef.size())) return;
            ef.erase(ef.begin() + row);
            ++a.project().structureVersion;
        }
        a.notifyChanged(true);
        a.commit(QStringLiteral("Remove effect"));
        rebuildEffects();
    });
    connect(m_fxList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0) { showEffect(-1); return; }
        showEffect(m_fxList->item(row)->data(Qt::UserRole).toInt());
    });
    connect(m_fxList, &QListWidget::itemChanged, this, [](QListWidgetItem* it) {
        auto& a = App::get();
        { auto g = a.project().lock(); if (auto* e = a.project().effect(a.selectedTrack(), it->data(Qt::UserRole).toInt())) e->bypass = it->checkState() != Qt::Checked; }
        a.commit(QStringLiteral("Bypass effect"));
    });

    connect(&a, &App::trackSelected, this, [this] { rebuildEffects(); for (auto* f : m_stripsHost->findChildren<QFrame*>("strip")) f->update(); });
    connect(&a, &App::projectChanged, this, [this] {
        rebuildStrips();
        rebuildEffects();
    });
    rebuildStrips();
    rebuildEffects();
}

QWidget* MixerPanel::makeStrip(int track) {
    auto& a = App::get();
    QString name, kind;
    QColor color;
    bool muted, solo;
    int number;
    {
        auto g = a.project().lock();
        const Track* tr = a.project().track(track);
        name = tr->name; color = tr->color; muted = tr->muted; solo = tr->solo;
        number = a.project().trackNumber(track);
        kind = track == MASTER_ID ? QStringLiteral("Master") : trackKindLabel(*tr);
    }
    auto* f = new StripFrame(track, color, m_stripsHost);
    f->setObjectName("strip");
    f->setFixedWidth(track == MASTER_ID ? 84 : 76);
    auto* l = new QVBoxLayout(f);
    l->setContentsMargins(4, 9, 4, 6);
    l->setSpacing(5);
    auto* lab = new QLabel(f);
    lab->setAlignment(Qt::AlignCenter);
    lab->setToolTip(QStringLiteral("%1 (%2)\nDouble-click to rename · Right click: options").arg(name, kind));
    QFont fn = lab->font(); fn.setWeight(QFont::DemiBold); lab->setFont(fn);
    lab->setText(lab->fontMetrics().elidedText(name, Qt::ElideRight, f->width() - 8));
    l->addWidget(lab);
    auto* kl = new QLabel(kind, f);
    kl->setAlignment(Qt::AlignCenter);
    kl->setProperty("dim", true);
    kl->setFont(Theme::uiFont(7.5));
    l->addWidget(kl);
    auto* pan = new Knob(f);
    pan->setCompact(true);
    pan->bind(QStringLiteral("tr/%1/pan").arg(track), QStringLiteral("Pan"));
    l->addWidget(pan, 0, Qt::AlignHCenter);

    // Fader + meter. The engine's gain is volume² × 1.4125 (+3 dB at the top).
    auto* fader = new Fader(f);
    fader->setObjectName("fader");
    auto toGain = [](float v) { return v * v * 1.4125f; };
    auto toVolume = [](float g) { return std::sqrt(std::max(0.f, g) / 1.4125f); };
    {
        auto g = a.project().lock();
        fader->setGain(toGain(a.project().track(track)->volume));
    }
    fader->setDefaultGain(toGain(0.8f));
    fader->setMeterSource([track](int c) { return App::get().engine().trackPeak(track, c); });
    auto* db = new QLabel(Fader::gainText(fader->gain()), f);
    db->setAlignment(Qt::AlignCenter);
    db->setFont(Theme::monoFont(8));
    db->setProperty("readout", true);
    connect(fader, &Fader::gainChanged, f, [track, db, toVolume](float g) {
        db->setText(Fader::gainText(g));
        auto& a = App::get();
        auto lock = a.project().lock();
        if (Track* t = a.project().track(track)) t->volume = toVolume(g);
    });
    connect(fader, &Fader::editingFinished, f, [] { App::get().commit(QStringLiteral("Volume")); });
    l->addWidget(fader, 1);
    l->addWidget(db);

    auto* btns = new QHBoxLayout;
    btns->setSpacing(3);
    btns->setContentsMargins(2, 0, 2, 0);
    auto* m = new QToolButton(f);
    m->setText(QStringLiteral("M"));
    m->setCheckable(true);
    m->setChecked(muted);
    m->setToolTip(QStringLiteral("Mute"));
    m->setProperty("mute", true);
    m->setFixedHeight(20);
    m->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(m, &QToolButton::toggled, f, [track](bool on) {
        auto& a = App::get();
        { auto g = a.project().lock(); if (Track* t = a.project().track(track)) t->muted = on; }
        a.commit(QStringLiteral("Mute"));
    });
    btns->addWidget(m);
    if (track != MASTER_ID) {
        auto* s = new QToolButton(f);
        s->setText(QStringLiteral("S"));
        s->setCheckable(true);
        s->setChecked(solo);
        s->setToolTip(QStringLiteral("Solo"));
        s->setProperty("solo", true);
        s->setFixedHeight(20);
        s->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        connect(s, &QToolButton::toggled, f, [track](bool on) {
            auto& a = App::get();
            { auto g = a.project().lock(); if (Track* t = a.project().track(track)) t->solo = on; }
            a.commit(QStringLiteral("Solo"));
        });
        btns->addWidget(s);
    }
    l->addLayout(btns);
    auto* num = new QLabel(track == MASTER_ID ? QStringLiteral("Master") : QString::number(number), f);
    num->setAlignment(Qt::AlignCenter);
    num->setProperty("dim", true);
    num->setFont(Theme::uiFont(7.5));
    l->addWidget(num);
    return f;
}

void MixerPanel::rebuildStrips() {
    auto& a = App::get();
    std::vector<int> ids;
    { auto g = a.project().lock(); for (auto& t : a.project().tracks) ids.push_back(t.id); }
    while (auto* item = m_strips->takeAt(0)) {
        if (auto* w = item->widget()) w->deleteLater();
        delete item;
    }
    for (int id : ids) m_strips->addWidget(makeStrip(id));
    m_strips->addWidget(makeStrip(MASTER_ID));
    // empty space after the master reads as the console background
    m_strips->addStretch(1);
    m_stripCount = int(ids.size());
}

void MixerPanel::rebuildRouting() {
    while (QLayoutItem* it = m_routingLayout->takeAt(0)) {
        if (it->widget()) it->widget()->deleteLater();
        if (it->layout()) {
            while (QLayoutItem* c = it->layout()->takeAt(0)) { if (c->widget()) c->widget()->deleteLater(); delete c; }
        }
        delete it;
    }
    auto& a = App::get();
    const int track = a.selectedTrack();
    // Buses this track can feed: bus tracks further down the list
    QList<QPair<int, QString>> buses;
    QMap<int, QString> names;
    int output = 0;
    std::vector<Send> sends;
    {
        auto g = a.project().lock();
        const Track* t = a.project().track(track);
        if (track == MASTER_ID || !t) { m_routing->hide(); return; }
        const int idx = a.project().trackIndex(track);
        for (size_t i = 0; i < a.project().tracks.size(); ++i) {
            const Track& o = a.project().tracks[i];
            names[o.id] = o.name;
            if (int(i) > idx && o.kind == TrackKind::Bus) buses << qMakePair(o.id, QStringLiteral("%1 · %2").arg(i + 1).arg(o.name));
        }
        output = t->output;
        sends = t->sends;
    }
    m_routing->show();
    auto label = [this](const QString& t) { auto* l = new QLabel(t, m_routing); l->setProperty("dim", true); return l; };

    // Output: the master or a bus (an insert further right)
    auto* outRow = new QHBoxLayout;
    outRow->addWidget(label(QStringLiteral("Output")));
    auto* out = new QComboBox(m_routing);
    out->addItem(QStringLiteral("Master"), 0);
    for (auto& [id, label] : buses) out->addItem(label, id);
    out->setCurrentIndex(std::max(0, out->findData(output)));
    out->setToolTip(QStringLiteral("Send this track to the master, or group it into a bus (e.g. all drums into one insert)."));
    connect(out, &QComboBox::activated, this, [out, track] {
        auto& a = App::get();
        { auto g = a.project().lock(); if (Track* t = a.project().track(track)) t->output = out->currentData().toInt(); }
        a.commit(QStringLiteral("Route track"));
    });
    outRow->addWidget(out, 1);

    // Sends
    auto* addSend = new QToolButton(m_routing);
    addSend->setText(QStringLiteral("Send"));
    addSend->setIcon(Icons::get(Icons::Id::Plus));
    addSend->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    addSend->setPopupMode(QToolButton::InstantPopup);
    addSend->setToolTip(QStringLiteral("Send a copy of this track to a bus (shared reverb, delay…)."));
    auto* sendMenu = new QMenu(addSend);
    for (auto& [busId, busLabel] : buses) {
        const int t = busId;
        if (std::any_of(sends.begin(), sends.end(), [t](const Send& s) { return s.target == t; })) continue;
        sendMenu->addAction(busLabel, this, [this, track, t] {
            auto& a = App::get();
            { auto g = a.project().lock(); if (Track* tr = a.project().track(track)) tr->sends.push_back({ t, 0.4f }); }
            a.commit(QStringLiteral("Add send"));
            rebuildRouting();
        });
    }
    addSend->setMenu(sendMenu);
    addSend->setEnabled(!sendMenu->isEmpty());
    outRow->addWidget(addSend);
    m_routingLayout->addLayout(outRow);

    for (size_t i = 0; i < sends.size(); ++i) {
        const int target = sends[i].target;
        auto* r = new QHBoxLayout;
        r->addWidget(label(QStringLiteral("→ %1").arg(names.value(target, QString::number(target)))));
        auto* level = new QSlider(Qt::Horizontal, m_routing);
        level->setRange(0, 100);
        level->setValue(int(std::round(sends[i].level * 100)));
        level->setToolTip(QStringLiteral("Send level"));
        connect(level, &QSlider::valueChanged, this, [track, target](int v) {
            auto& a = App::get();
            auto g = a.project().lock();
            if (Track* tr = a.project().track(track)) for (auto& sd : tr->sends) if (sd.target == target) sd.level = v / 100.f;
        });
        connect(level, &QSlider::sliderReleased, this, [] { App::get().commit(QStringLiteral("Send level")); });
        r->addWidget(level, 1);
        auto* rm = new QToolButton(m_routing);
        rm->setIcon(Icons::get(Icons::Id::Trash));
        rm->setProperty("flat", true);
        rm->setToolTip(QStringLiteral("Remove this send"));
        connect(rm, &QToolButton::clicked, this, [this, track, target] {
            auto& a = App::get();
            {
                auto g = a.project().lock();
                if (!a.project().track(track)) return;
                auto& v = a.project().track(track)->sends;
                v.erase(std::remove_if(v.begin(), v.end(), [target](const Send& s) { return s.target == target; }), v.end());
            }
            a.commit(QStringLiteral("Remove send"));
            rebuildRouting();
        });
        r->addWidget(rm);
        m_routingLayout->addLayout(r);
    }
}

void MixerPanel::rebuildEffects() {
    rebuildRouting();
    auto& a = App::get();
    const int track = a.selectedTrack();
    QSignalBlocker b(m_fxList);
    const int keep = m_fxList->currentRow();
    m_fxList->clear();
    int firstUid = -1;
    {
        auto g = a.project().lock();
        if (!a.project().track(track)) return;
        auto& tr = *a.project().track(track);
        m_fxTitle->setText(QStringLiteral("Effects · %1").arg(tr.name));
        for (auto& e : tr.effects) {
            auto* it = new QListWidgetItem(e.type == EffectType::Vst3 ? e.pluginName + QStringLiteral(" (VST3)") : effectName(e.type));
            it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
            it->setCheckState(e.bypass ? Qt::Unchecked : Qt::Checked);
            it->setData(Qt::UserRole, e.uid);
            m_fxList->addItem(it);
            if (firstUid < 0) firstUid = e.uid;
        }
    }
    if (m_fxList->count() == 0) { showEffect(-1); return; }
    int row = std::clamp(keep, 0, m_fxList->count() - 1);
    m_fxList->setCurrentRow(row);
    showEffect(m_fxList->item(row)->data(Qt::UserRole).toInt());
}

void MixerPanel::showEffect(int uid) {
    auto& a = App::get();
    const int track = a.selectedTrack();
    if (uid == m_shownEffect && m_fxEditor) { m_fxEditor->refresh(); return; }
    while (auto* item = m_fxEditorLayout->takeAt(0)) {
        if (auto* w = item->widget()) w->deleteLater();
        delete item;
    }
    m_fxEditor = nullptr;
    m_shownEffect = uid;
    if (uid < 0) {
        auto* l = new QLabel(QStringLiteral("No effect on this track.\nClick \"Effect\" to add one (EQ, compressor, reverb…)."), m_fxEditorHost);
        l->setProperty("dim", true);
        l->setWordWrap(true);
        m_fxEditorLayout->addWidget(l);
        m_fxEditorLayout->addStretch(1);
        return;
    }
    EffectType type;
    {
        auto g = a.project().lock();
        EffectSlot* e = a.project().effect(track, uid);
        if (!e) return;
        type = e->type;
    }
    if (type == EffectType::Vst3) {
        auto* btn = new QPushButton(QStringLiteral("Open plugin editor"), m_fxEditorHost);
        connect(btn, &QPushButton::clicked, this, [uid] {
            if (auto* p = App::get().engine().effectPlugin(uid)) p->showEditor();
            else QMessageBox::warning(nullptr, QStringLiteral("Plugin"), QStringLiteral("The plugin could not be loaded."));
        });
        m_fxEditorLayout->addWidget(btn);
        m_fxEditorLayout->addStretch(1);
        return;
    }
    if (type == EffectType::Compressor) {
        auto* tip = new QLabel(QStringLiteral("Sidechain: enter the kick's track number (shown on its mixer strip) so this track ducks on every kick."), m_fxEditorHost);
        tip->setProperty("dim", true);
        tip->setWordWrap(true);
        m_fxEditorLayout->addWidget(tip);
    }
    auto* bar = new PresetBar(presets::kindFor(type),
        [track, uid] {
            auto& a = App::get();
            auto g = a.project().lock();
            const EffectSlot* e = a.project().effect(track, uid);
            return e ? e->params : std::vector<float>{};
        },
        [this, track, uid](const presets::Preset& p) {
            auto& a = App::get();
            { auto g = a.project().lock(); if (EffectSlot* e = a.project().effect(track, uid)) presets::apply(p, e->params); }
            if (m_fxEditor) m_fxEditor->refresh();
            a.commit(QStringLiteral("Effect preset"));
        }, m_fxEditorHost);
    m_fxEditorLayout->addWidget(bar);
    m_fxEditor = new ParamPanel(effectParams(type), QStringLiteral("fx/%1/%2/").arg(track).arg(uid), m_fxEditorHost);
    m_fxEditorLayout->addWidget(m_fxEditor);
    m_fxEditorLayout->addStretch(1);
}

} // namespace halfstar

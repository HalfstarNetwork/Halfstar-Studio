#include "InspectorPanel.h"
#include "Theme.h"
#include "core/App.h"
#include "widgets/ParamPanel.h"
#include "widgets/WaveformView.h"

#include <QComboBox>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace halfstar {

InspectorPanel::InspectorPanel(QWidget* parent) : QWidget(parent) {
    setAcceptDrops(true);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_content = new QWidget;
    m_content->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_layout = new QVBoxLayout(m_content);
    m_layout->setContentsMargins(10, 10, 10, 10);
    m_layout->setSpacing(8);
    scroll->setWidget(m_content);
    outer->addWidget(scroll);

    auto& a = App::get();
    connect(&a, &App::channelSelected, this, &InspectorPanel::rebuild);
    connect(&a, &App::projectChanged, this, [this] {
        auto& a = App::get();
        bool exists;
        { auto g = a.project().lock(); exists = a.project().channel(m_channel) != nullptr; }
        if (!exists || m_channel != a.selectedChannel()) rebuild();
        else if (m_params) m_params->refresh();
    });
    rebuild();
}

void InspectorPanel::rebuild() {
    auto& a = App::get();
    while (auto* item = m_layout->takeAt(0)) {
        if (auto* w = item->widget()) w->deleteLater();
        if (auto* l = item->layout()) { while (auto* i2 = l->takeAt(0)) { if (i2->widget()) i2->widget()->deleteLater(); delete i2; } }
        delete item;
    }
    m_params = nullptr;
    m_wave = nullptr;
    m_channel = a.selectedChannel();

    Channel ch;
    {
        auto g = a.project().lock();
        const Channel* c = a.project().channel(m_channel);
        if (!c) {
            auto* l = new QLabel(QStringLiteral("Clique sur un instrument dans le Séquenceur pour voir ses réglages."), m_content);
            l->setWordWrap(true);
            l->setProperty("dim", true);
            m_layout->addWidget(l);
            m_layout->addStretch(1);
            return;
        }
        ch = *c;
    }

    auto* title = new QLabel(ch.name, m_content);
    title->setProperty("title", true);
    title->setStyleSheet(QStringLiteral("border-left:4px solid %1;padding-left:8px;").arg(ch.color.name()));
    m_layout->addWidget(title);
    auto* sub = new QLabel(instrumentName(ch.type) + QStringLiteral(" · piste de mixage %1").arg(ch.mixerTrack), m_content);
    sub->setProperty("dim", true);
    m_layout->addWidget(sub);

    const QString prefix = QStringLiteral("ch/%1/p/").arg(ch.id);
    switch (ch.type) {
    case InstrumentType::Sampler: {
        m_wave = new WaveformView(m_content);
        m_wave->setColor(ch.color);
        m_wave->setSample(SampleCache::instance().get(ch.samplePath));
        m_wave->setSlices(ch.params[SamplerP::Slices] >= 0.5f ? ch.slicePoints : std::vector<float> {});
        m_wave->setStart(ch.params[SamplerP::Start]);
        connect(m_wave, &WaveformView::sliceClicked, this, [this](int idx) {
            auto& a = App::get();
            int root;
            { auto g = a.project().lock(); root = int(a.project().channel(m_channel)->params[SamplerP::RootKey]); }
            a.engine().liveNote(m_channel, root + idx, 0.85f, true);
            a.engine().liveNote(m_channel, root + idx, 0.f, false);
        });
        m_layout->addWidget(m_wave);
        auto* row = new QVBoxLayout;
        auto* load = new QPushButton(QStringLiteral("Charger un sample…"), m_content);
        connect(load, &QPushButton::clicked, this, [this] {
            QString f = QFileDialog::getOpenFileName(this, QStringLiteral("Choisir un sample"), App::kitDir(),
                                                     QStringLiteral("Audio (*.wav *.mp3 *.flac *.ogg *.aif *.aiff)"));
            if (!f.isEmpty()) loadSample(f);
        });
        row->addWidget(load);
        auto* chop = new QPushButton(QStringLiteral("Écrire les tranches dans le pattern"), m_content);
        chop->setToolTip(QStringLiteral("Écrit les tranches dans le pattern courant, une par pas : point de départ idéal pour re-chopper une boucle"));
        connect(chop, &QPushButton::clicked, this, &InspectorPanel::fillPatternWithSlices);
        row->addWidget(chop);
        m_layout->addLayout(row);
        auto* tip = new QLabel(QStringLiteral("Découpage : choisis 4/8/16 tranches ou « Auto ». La tranche 1 se joue sur la note racine (C5), "
                                              "la 2 sur la note au-dessus, etc. Clique sur la forme d'onde pour écouter une tranche."), m_content);
        tip->setWordWrap(true);
        tip->setProperty("dim", true);
        m_layout->addWidget(tip);
        break;
    }
    case InstrumentType::Bass808:
    case InstrumentType::Synth: {
        auto* row = new QHBoxLayout;
        auto* pl = new QLabel(QStringLiteral("Préréglage"), m_content);
        pl->setProperty("dim", true);
        row->addWidget(pl);
        auto* presets = new QComboBox(m_content);
        presets->addItem(QStringLiteral("— choisir —"));
        if (ch.type == InstrumentType::Synth) for (auto& p : synthPresets()) presets->addItem(p.name);
        else for (auto& p : b808Presets()) presets->addItem(p.name);
        row->addWidget(presets, 1);
        m_layout->addLayout(row);
        const bool synth = ch.type == InstrumentType::Synth;
        connect(presets, &QComboBox::activated, this, [this, synth](int i) {
            if (i <= 0) return;
            auto& a = App::get();
            {
                auto g = a.project().lock();
                Channel* c = a.project().channel(m_channel);
                if (!c) return;
                if (synth) for (auto& [idx, v] : synthPresets()[size_t(i - 1)].values) c->params[size_t(idx)] = v;
                else for (auto& [idx, v] : b808Presets()[size_t(i - 1)].values) c->params[size_t(idx)] = v;
            }
            if (m_params) m_params->refresh();
            a.commit(QStringLiteral("Préréglage"));
        });
        if (!synth) {
            auto* tip = new QLabel(QStringLiteral("Astuce : coche « Slide » dans le Piano roll (ou double-clique une note) pour faire glisser la 808 vers la note suivante."), m_content);
            tip->setWordWrap(true);
            tip->setProperty("dim", true);
            m_layout->addWidget(tip);
        }
        break;
    }
    case InstrumentType::Vst3: {
        auto* btn = new QPushButton(QStringLiteral("Ouvrir l'interface de %1").arg(ch.pluginName), m_content);
        connect(btn, &QPushButton::clicked, this, [this] {
            if (auto* p = App::get().engine().channelPlugin(m_channel)) p->showEditor();
            else QMessageBox::warning(this, QStringLiteral("Plugin"), QStringLiteral("Le plugin n'a pas pu être chargé.\n%1").arg(App::get().engine().lastError()));
        });
        m_layout->addWidget(btn);
        break;
    }
    }

    if (ch.type != InstrumentType::Vst3) {
        m_params = new ParamPanel(instrumentParams(ch.type), prefix, m_content);
        connect(m_params, &ParamPanel::paramEdited, this, [this](int idx) {
            auto& a = App::get();
            InstrumentType t;
            { auto g = a.project().lock(); const Channel* c = a.project().channel(m_channel); if (!c) return; t = c->type; }
            if (t == InstrumentType::Sampler && (idx == SamplerP::Slices || idx == SamplerP::Start)) updateSlices();
        });
        m_layout->addWidget(m_params);
    }
    m_layout->addStretch(1);
}

void InspectorPanel::loadSample(const QString& path) {
    auto& a = App::get();
    QString err;
    if (!SampleCache::instance().get(path, &err)) { QMessageBox::warning(this, QStringLiteral("Sample"), err); return; }
    {
        auto g = a.project().lock();
        Channel* c = a.project().channel(m_channel);
        if (!c || c->type != InstrumentType::Sampler) return;
        c->samplePath = path;
        if (c->name == QStringLiteral("Sampler")) c->name = QFileInfo(path).completeBaseName();
        c->slicePoints.clear();
        c->params[SamplerP::Slices] = 0;
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Charger un sample"));
    rebuild();
}

void InspectorPanel::updateSlices() {
    auto& a = App::get();
    std::vector<float> pts;
    int mode;
    QString path;
    { auto g = a.project().lock(); const Channel* c = a.project().channel(m_channel); if (!c) return; mode = int(c->params[SamplerP::Slices]); path = c->samplePath; }
    SamplePtr s = SampleCache::instance().get(path);
    if (s && mode > 0) {
        if (mode == 4) pts = SampleCache::detectTransients(*s, 32);
        else { int n = mode == 1 ? 4 : mode == 2 ? 8 : 16; for (int i = 0; i < n; ++i) pts.push_back(float(i) / n); }
    }
    { auto g = a.project().lock(); if (Channel* c = a.project().channel(m_channel)) c->slicePoints = pts; }
    float start;
    { auto g = a.project().lock(); start = a.project().channel(m_channel)->params[SamplerP::Start]; }
    if (m_wave) { m_wave->setSlices(pts); m_wave->setStart(start); }
}

void InspectorPanel::fillPatternWithSlices() {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Channel* c = a.project().channel(m_channel);
        Pattern* p = a.project().pattern(a.currentPattern());
        if (!c || !p) return;
        if (c->slicePoints.size() < 2) {
            g.unlock();
            QMessageBox::information(this, QStringLiteral("Découpage"), QStringLiteral("Choisis d'abord un découpage (4, 8, 16 tranches ou Auto)."));
            return;
        }
        auto& notes = p->notes[c->id];
        notes.clear();
        const int root = int(c->params[SamplerP::RootKey]);
        const int n = int(c->slicePoints.size());
        p->lengthSteps = std::max(p->lengthSteps, ((n + 15) / 16) * 16);
        for (int i = 0; i < n; ++i) notes.push_back({ i * TICKS_PER_STEP, TICKS_PER_STEP, root + i, 0.85f, 1, false });
    }
    emit a.patternChanged(a.currentPattern());
    a.commit(QStringLiteral("Tranches vers pattern"));
}

void InspectorPanel::dragEnterEvent(QDragEnterEvent* e) { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
void InspectorPanel::dropEvent(QDropEvent* e) {
    const auto urls = e->mimeData()->urls();
    if (!urls.isEmpty()) loadSample(urls.first().toLocalFile());
}

} // namespace halfstar

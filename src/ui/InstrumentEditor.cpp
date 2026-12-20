#include "InstrumentEditor.h"
#include "TrackActions.h"
#include "Theme.h"
#include "core/App.h"
#include "widgets/ParamPanel.h"
#include "widgets/PresetBar.h"
#include "widgets/WaveformView.h"

#include <QComboBox>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QHBoxLayout>
#include <QToolButton>
#include <QFrame>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace halfstar {

InstrumentEditor::InstrumentEditor(int trackId, QWidget* parent) : QWidget(parent), m_channel(trackId) {
    setAcceptDrops(true);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    m_header = new QFrame(this);
    m_header->setProperty("toolbar", true);
    m_headerLayout = new QHBoxLayout(m_header);
    m_headerLayout->setContentsMargins(10, 5, 8, 5);
    m_headerLayout->setSpacing(6);
    outer->addWidget(m_header);
    auto* scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_content = new QWidget;
    m_content->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_layout = new QVBoxLayout(m_content);
    m_layout->setContentsMargins(12, 12, 12, 12);
    m_layout->setSpacing(10);
    scroll->setWidget(m_content);
    outer->addWidget(scroll);

    auto& a = App::get();
    connect(&a, &App::projectChanged, this, [this] {
        auto& a = App::get();
        bool exists, typeChanged = false;
        QString name;
        {
            auto g = a.project().lock();
            const Track* t = a.project().track(m_channel);
            exists = t && t->isInstrument();
            if (exists) { name = t->name; typeChanged = int(t->type) != m_type; }
        }
        if (!exists) { emit trackRemoved(); return; }
        emit titleChanged(name);
        if (typeChanged) rebuild();
        else if (m_params) m_params->refresh();
    });
    rebuild();
}

void InstrumentEditor::rebuild() {
    auto& a = App::get();
    while (auto* item = m_layout->takeAt(0)) {
        if (auto* w = item->widget()) w->deleteLater();
        if (auto* l = item->layout()) { while (auto* i2 = l->takeAt(0)) { if (i2->widget()) i2->widget()->deleteLater(); delete i2; } }
        delete item;
    }
    while (auto* item = m_headerLayout->takeAt(0)) {
        if (auto* w = item->widget()) w->deleteLater();
        delete item;
    }
    m_params = nullptr;
    m_wave = nullptr;

    Track ch;
    {
        auto g = a.project().lock();
        const Track* c = a.project().track(m_channel);
        if (!c) {
            auto* l = new QLabel(QStringLiteral("This track has no instrument."), m_content);
            l->setWordWrap(true);
            l->setProperty("dim", true);
            m_layout->addWidget(l);
            m_layout->addStretch(1);
            return;
        }
        ch = *c;
        m_type = int(ch.type);
    }

    // Header: colour chip, name and kind, then the presets and actions
    auto* chip = new QFrame(m_header);
    chip->setFixedSize(4, 18);
    chip->setStyleSheet(QStringLiteral("background: %1; border-radius: 2px;").arg(ch.color.name()));
    m_headerLayout->addWidget(chip);
    auto* title = new QLabel(ch.name, m_header);
    title->setProperty("title", true);
    m_headerLayout->addWidget(title);
    int number;
    { auto g = a.project().lock(); number = a.project().trackNumber(ch.id); }
    auto* sub = new QLabel(trackKindLabel(ch) + QStringLiteral(" · track %1").arg(number), m_header);
    sub->setProperty("dim", true);
    m_headerLayout->addWidget(sub);
    m_headerLayout->addStretch(1);
    auto headerButton = [this](const QString& text, const QString& tip) {
        auto* b = new QToolButton(m_header);
        b->setText(text);
        b->setToolTip(tip);
        b->setProperty("framed", true);
        m_headerLayout->addWidget(b);
        return b;
    };

    const QString prefix = QStringLiteral("tr/%1/p/").arg(ch.id);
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
            { auto g = a.project().lock(); root = int(a.project().track(m_channel)->params[SamplerP::RootKey]); }
            a.engine().liveNote(m_channel, root + idx, 0.85f, true);
            a.engine().liveNote(m_channel, root + idx, 0.f, false);
        });
        m_wave->setToolTip(QStringLiteral("Click to audition a slice. Slicing: choose 4/8/16 slices or Auto; slice 1 plays on the root note (C5), "
                                          "slice 2 on the next note up, and so on."));
        m_wave->setMinimumHeight(120);
        m_layout->addWidget(m_wave);
        auto* load = headerButton(QStringLiteral("Load sample…"), QStringLiteral("Replace the sample (or drop an audio file here)"));
        const QString startDir = ch.samplePath.isEmpty() ? QString() : QFileInfo(ch.samplePath).absolutePath();
        connect(load, &QToolButton::clicked, this, [this, startDir] {
            QString f = QFileDialog::getOpenFileName(this, QStringLiteral("Choose a sample"), startDir,
                                                     QStringLiteral("Audio (*.wav *.mp3 *.flac *.ogg *.aif *.aiff)"));
            if (!f.isEmpty()) loadSample(f);
        });
        auto* chop = headerButton(QStringLiteral("Slices → loop"),
                                  QStringLiteral("Writes the slices into the clip on the loop section, one per step: a great starting point to rechop a loop"));
        connect(chop, &QToolButton::clicked, this, &InstrumentEditor::fillPatternWithSlices);
        break;
    }
    case InstrumentType::Bass808:
    case InstrumentType::Synth: {
        const bool synth = ch.type == InstrumentType::Synth;
        if (!synth) {
            sub->setToolTip(QStringLiteral("Tip: enable \"Slide\" in the Piano roll (or double-click a note) to make the 808 glide into the next note."));
        }
        break;
    }
    case InstrumentType::Vst3: {
        auto* btn = headerButton(QStringLiteral("Open %1 editor").arg(ch.pluginName), QStringLiteral("Show the plugin's own window"));
        connect(btn, &QToolButton::clicked, this, [this] {
            if (auto* p = App::get().engine().trackPlugin(m_channel)) p->showEditor();
            else QMessageBox::warning(this, QStringLiteral("Plugin"), QStringLiteral("The plugin could not be loaded.\n%1").arg(App::get().engine().lastError()));
        });
        break;
    }
    }

    if (ch.type != InstrumentType::Vst3) {
        const int chId = m_channel;
        auto* bar = new PresetBar(presets::kindFor(ch.type),
            [chId] {
                auto& a = App::get();
                auto g = a.project().lock();
                const Track* c = a.project().track(chId);
                return c ? c->params : std::vector<float>{};
            },
            [this, chId](const presets::Preset& p) {
                auto& a = App::get();
                { auto g = a.project().lock(); if (Track* c = a.project().track(chId)) presets::apply(p, c->params); }
                if (m_params) m_params->refresh();
                a.commit(QStringLiteral("Preset"));
            }, m_header);
        bar->setFixedWidth(320);
        m_headerLayout->insertWidget(m_headerLayout->count() - (ch.type == InstrumentType::Sampler ? 2 : 0), bar);
        m_params = new ParamPanel(instrumentParams(ch.type), prefix, m_content);
        connect(m_params, &ParamPanel::paramEdited, this, [this](int idx) {
            auto& a = App::get();
            InstrumentType t;
            { auto g = a.project().lock(); const Track* c = a.project().track(m_channel); if (!c) return; t = c->type; }
            if (t == InstrumentType::Sampler && (idx == SamplerP::Slices || idx == SamplerP::Start)) updateSlices();
        });
        m_layout->addWidget(m_params);
    }
    m_layout->addStretch(1);
}

void InstrumentEditor::loadSample(const QString& path) {
    auto& a = App::get();
    QString err;
    if (!SampleCache::instance().get(path, &err)) { QMessageBox::warning(this, QStringLiteral("Sample"), err); return; }
    {
        auto g = a.project().lock();
        Track* c = a.project().track(m_channel);
        if (!c || c->type != InstrumentType::Sampler) return;
        c->samplePath = path;
        if (c->name == QStringLiteral("Sampler")) c->name = QFileInfo(path).completeBaseName();
        c->slicePoints.clear();
        c->params[SamplerP::Slices] = 0;
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Load sample"));
    rebuild();
}

void InstrumentEditor::updateSlices() {
    auto& a = App::get();
    std::vector<float> pts;
    int mode;
    QString path;
    { auto g = a.project().lock(); const Track* c = a.project().track(m_channel); if (!c) return; mode = int(c->params[SamplerP::Slices]); path = c->samplePath; }
    SamplePtr s = SampleCache::instance().get(path);
    if (s && mode > 0) {
        if (mode == 4) pts = SampleCache::detectTransients(*s, 32);
        else { int n = mode == 1 ? 4 : mode == 2 ? 8 : 16; for (int i = 0; i < n; ++i) pts.push_back(float(i) / n); }
    }
    { auto g = a.project().lock(); if (Track* c = a.project().track(m_channel)) c->slicePoints = pts; }
    float start;
    { auto g = a.project().lock(); start = a.project().track(m_channel)->params[SamplerP::Start]; }
    if (m_wave) { m_wave->setSlices(pts); m_wave->setStart(start); }
}

void InstrumentEditor::fillPatternWithSlices() {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        const Track* c = a.project().track(m_channel);
        if (!c) return;
        if (c->slicePoints.size() < 2) {
            g.unlock();
            QMessageBox::information(this, QStringLiteral("Slicing"), QStringLiteral("Choose a slicing mode first (4, 8, 16 slices or Auto)."));
            return;
        }
    }
    const int clipId = a.clipForSection(m_channel, true);
    {
        auto g = a.project().lock();
        const Track* c = a.project().track(m_channel);
        Clip* clip = a.project().clip(clipId);
        Pattern* p = clip ? a.project().pattern(clip->patternId) : nullptr;
        if (!c || !p) return;
        const int root = int(c->params[SamplerP::RootKey]);
        const int n = int(c->slicePoints.size());
        p->notes.clear();
        p->length = std::max(p->length, ((n + 15) / 16) * TICKS_PER_BAR);
        for (int i = 0; i < n; ++i) p->notes.push_back({ i * TICKS_PER_STEP, TICKS_PER_STEP, root + i, 0.85f, 1, false });
    }
    emit a.notesChanged(0);
    a.commit(QStringLiteral("Slices to clip"));
}

void InstrumentEditor::dragEnterEvent(QDragEnterEvent* e) { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
void InstrumentEditor::dropEvent(QDropEvent* e) {
    const auto urls = e->mimeData()->urls();
    if (!urls.isEmpty()) loadSample(urls.first().toLocalFile());
}

} // namespace halfstar

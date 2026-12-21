#include "Instrument.h"
#include "core/App.h"
#include "core/Presets.h"
#include "ui/Theme.h"
#include "ui/TrackActions.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QUrl>

namespace halfstar {

InstrumentController::InstrumentController(QObject* parent) : QObject(parent) {
    connect(&App::get(), &App::projectChanged, this, &InstrumentController::changed);
}

void InstrumentController::setTrackId(int id) {
    if (id == m_track) return;
    m_track = id;
    emit trackIdChanged();
    emit changed();
}

bool InstrumentController::exists() const {
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(m_track);
    return t && t->isInstrument();
}
QString InstrumentController::name() const {
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(m_track);
    return t ? t->name : QString();
}
QString InstrumentController::subtitle() const {
    auto& p = App::get().project();
    auto g = p.lock();
    const Track* t = p.track(m_track);
    return t ? trackKindLabel(*t) + QStringLiteral(" · track %1").arg(p.trackNumber(t->id)) : QString();
}
QColor InstrumentController::color() const {
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(m_track);
    return t ? t->color : QColor();
}
int InstrumentController::typeIndex() const {
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(m_track);
    return t ? int(t->type) : -1;
}
QString InstrumentController::type() const {
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(m_track);
    if (!t) return {};
    switch (t->type) {
    case InstrumentType::Sampler: return QStringLiteral("sampler");
    case InstrumentType::Bass808: return QStringLiteral("808");
    case InstrumentType::Synth: return QStringLiteral("synth");
    case InstrumentType::Vst3: return QStringLiteral("vst3");
    }
    return QStringLiteral("native");
}
QString InstrumentController::pluginName() const {
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(m_track);
    return t ? t->pluginName : QString();
}
QString InstrumentController::presetKind() const {
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(m_track);
    return t && t->type != InstrumentType::Vst3 ? presets::kindFor(t->type) : QString();
}
QString InstrumentController::hint() const {
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(m_track);
    if (!t) return {};
    if (t->type == InstrumentType::Bass808)
        return QStringLiteral("Tip: enable “Slide” in the Piano roll (or double-click a note) to make the 808 glide into the next note.");
    if (t->type == InstrumentType::Sampler)
        return QStringLiteral("Click the waveform to audition a slice. Slice 1 plays on the root note (C5), slice 2 on the next note up, and so on.");
    return {};
}

void InstrumentController::loadSampleDialog() {
    QString startDir;
    {
        auto g = App::get().project().lock();
        if (const Track* t = App::get().project().track(m_track); t && !t->samplePath.isEmpty())
            startDir = QFileInfo(t->samplePath).absolutePath();
    }
    const QString f = QFileDialog::getOpenFileName(nullptr, QStringLiteral("Choose a sample"), startDir,
                                                   QStringLiteral("Audio (*.wav *.mp3 *.flac *.ogg *.aif *.aiff)"));
    if (!f.isEmpty()) loadSample(f);
}

void InstrumentController::loadSample(const QString& pathOrUrl) {
    const QString path = pathOrUrl.startsWith(QStringLiteral("file:")) ? QUrl(pathOrUrl).toLocalFile() : pathOrUrl;
    auto& a = App::get();
    QString err;
    if (!SampleCache::instance().get(path, &err)) { QMessageBox::warning(nullptr, QStringLiteral("Sample"), err); return; }
    {
        auto g = a.project().lock();
        Track* c = a.project().track(m_track);
        if (!c || c->type != InstrumentType::Sampler) return;
        c->samplePath = path;
        if (c->name == QStringLiteral("Sampler")) c->name = QFileInfo(path).completeBaseName();
        c->slicePoints.clear();
        c->params[SamplerP::Slices] = 0;
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Load sample"));
    emit slicesChanged();
}

void InstrumentController::onParamEdited(const QString& id) {
    if (id == prefix() + QString::number(SamplerP::Slices) || id == prefix() + QString::number(SamplerP::Start)) {
        if (type() == QStringLiteral("sampler")) updateSlices();
    }
}

void InstrumentController::updateSlices() {
    auto& a = App::get();
    std::vector<float> pts;
    int mode;
    QString path;
    { auto g = a.project().lock(); const Track* c = a.project().track(m_track); if (!c) return; mode = int(c->params[SamplerP::Slices]); path = c->samplePath; }
    SamplePtr s = SampleCache::instance().get(path);
    if (s && mode > 0) {
        if (mode == 4) pts = SampleCache::detectTransients(*s, 32);
        else { const int n = mode == 1 ? 4 : mode == 2 ? 8 : 16; for (int i = 0; i < n; ++i) pts.push_back(float(i) / n); }
    }
    { auto g = a.project().lock(); if (Track* c = a.project().track(m_track)) c->slicePoints = pts; }
    emit slicesChanged();
}

void InstrumentController::slicesToLoop() {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        const Track* c = a.project().track(m_track);
        if (!c) return;
        if (c->slicePoints.size() < 2) {
            g.unlock();
            QMessageBox::information(nullptr, QStringLiteral("Slicing"), QStringLiteral("Choose a slicing mode first (4, 8, 16 slices or Auto)."));
            return;
        }
    }
    const int clipId = a.clipForSection(m_track, true);
    {
        auto g = a.project().lock();
        const Track* c = a.project().track(m_track);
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

void InstrumentController::openPluginEditor() {
    if (auto* p = App::get().engine().trackPlugin(m_track)) p->showEditor();
    else QMessageBox::warning(nullptr, QStringLiteral("Plugin"), QStringLiteral("The plugin could not be loaded.\n%1").arg(App::get().engine().lastError()));
}

void InstrumentController::auditionSlice(int idx) {
    auto& a = App::get();
    int root;
    { auto g = a.project().lock(); const Track* t = a.project().track(m_track); if (!t) return; root = int(t->params[SamplerP::RootKey]); }
    a.engine().liveNote(m_track, root + idx, 0.85f, true);
    a.engine().liveNote(m_track, root + idx, 0.f, false);
}

// ===========================================================================
// Waveform
// ===========================================================================
WaveformItem::WaveformItem(QQuickItem* parent) : QQuickPaintedItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setAntialiasing(true);
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
    connect(&App::get(), &App::projectChanged, this, [this] { update(); });
}

void WaveformItem::paint(QPainter* pp) {
    QPainter& p = *pp;
    const auto& t = Theme::c();
    SamplePtr sample;
    std::vector<float> slices;
    float start = 0;
    QColor col;
    {
        auto g = App::get().project().lock();
        const Track* tr = App::get().project().track(m_track);
        if (tr) {
            sample = SampleCache::instance().get(tr->samplePath);
            if (tr->params[SamplerP::Slices] >= 0.5f) slices = tr->slicePoints;
            start = tr->params[SamplerP::Start];
            col = tr->color;
        }
    }
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r(0.5, 0.5, width() - 1, height() - 1);
    p.setPen(t.border);
    p.setBrush(t.window);
    p.drawRoundedRect(r, 8, 8);
    if (!sample || sample->peaks.empty()) {
        p.setPen(t.textDim);
        p.setFont(Theme::uiFont());
        p.drawText(r, Qt::AlignCenter, QStringLiteral("Drop a sample here, or click “Load sample”"));
        return;
    }
    if (!col.isValid()) col = t.accent;
    const auto& pk = sample->peaks;
    const QRectF in = r.adjusted(6, 6, -6, -6);
    const float mid = float(in.center().y());
    const float h = float(in.height()) * 0.48f;
    QPainterPath path;
    const int w = int(in.width());
    for (int x = 0; x < w; ++x) {
        const float y = pk[size_t(x * int(pk.size()) / std::max(1, w))] * h;
        path.moveTo(in.left() + x, mid - y);
        path.lineTo(in.left() + x, mid + y);
    }
    p.setPen(QPen(col, 1));
    p.drawPath(path);
    if (start > 0) {
        const float x = float(in.left() + start * in.width());
        p.fillRect(QRectF(in.left(), in.top(), x - in.left(), in.height()), QColor(0, 0, 0, 110));
    }
    if (slices.size() > 1) {
        p.setFont(Theme::uiFont(7.5));
        for (size_t i = 0; i < slices.size(); ++i) {
            const float x = float(in.left() + slices[i] * in.width());
            p.setPen(QPen(t.accent2, 1));
            p.drawLine(QPointF(x, in.top()), QPointF(x, in.bottom()));
            p.setPen(t.text);
            p.drawText(QPointF(x + 3, in.top() + 11), QString::number(i + 1));
        }
    }
}

void WaveformItem::mousePressEvent(QMouseEvent* e) {
    std::vector<float> slices;
    {
        auto g = App::get().project().lock();
        if (const Track* tr = App::get().project().track(m_track)) slices = tr->slicePoints;
    }
    if (slices.size() < 2) return;
    const float f = float((e->position().x() - 6) / std::max(1.0, width() - 12));
    int idx = 0;
    for (size_t i = 0; i < slices.size(); ++i) if (f >= slices[i]) idx = int(i);
    emit sliceClicked(idx);
}

} // namespace halfstar

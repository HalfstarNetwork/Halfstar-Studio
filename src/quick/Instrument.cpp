#include "Instrument.h"
#include "core/App.h"
#include "audio/SampleAnalysis.h"
#include "audio/SampleEdit.h"
#include "audio/SoundBank.h"
#include "core/OwnInstruments.h"
#include "core/PluginManager.h"
#include "core/Presets.h"
#include "core/Sampling.h"
#include "ui/TrackActions.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QSettings>
#include <QUrl>
#include <algorithm>
#include <cmath>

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
    case InstrumentType::DrumPads: return QStringLiteral("pads");
    case InstrumentType::SoundFont: return QStringLiteral("soundfont");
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
    return t && t->type != InstrumentType::Vst3 && t->type != InstrumentType::DrumPads && t->type != InstrumentType::SoundFont ? presets::kindFor(t->type) : QString();
}
QString InstrumentController::hint() const {
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(m_track);
    if (!t) return {};
    if (t->type == InstrumentType::Bass808)
        return QStringLiteral("Tip: enable “Slide” in the Piano roll (or double-click a note) to make the 808 glide into the next note.");
    if (t->type == InstrumentType::Sampler)
        return QStringLiteral("Click the waveform to hear it, turn the wheel to zoom. With slices, slice 1 plays on the root note, slice 2 on the next note up, and so on.");
    if (t->type == InstrumentType::SoundFont) {
        if (t->samplePath.isEmpty()) return QStringLiteral("Load a SoundFont (.sf2, .sf3) or an SFZ file, or drop it here. Many are free: pianos, orchestras, drums, old synths…");
        return App::get().engine().bankError(m_track);
    }
    return {};
}

// What a plugin that takes a sound says about it ("File" in its descriptor)
static QJsonObject takesSound(const Track* t) {
    const auto* plugin = t && t->isInstrument() && isNative(t->type) ? PluginManager::instance().provider(nativeProvides(t->type)) : nullptr;
    return plugin ? plugin->file : QJsonObject();
}
QVariantMap InstrumentController::givenSound() const {
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(m_track);
    const QJsonObject file = takesSound(t);
    if (file.isEmpty()) return {};
    return { { "title", file.value("Title").toString() }, { "tip", file.value("Tip").toString() }, { "file", t->samplePath },
             { "name", QFileInfo(t->samplePath).completeBaseName().left(32) }, { "lost", !t->samplePath.isEmpty() && !QFileInfo::exists(t->samplePath) } };
}
void InstrumentController::chooseSound() {
    const QVariantMap now = givenSound();
    const QString before = now.value("file").toString();
    const QString f = QFileDialog::getOpenFileName(nullptr, now.value("title").toString(), before.isEmpty() ? QString() : QFileInfo(before).absolutePath(),
                                                   QStringLiteral("Audio (*.wav *.mp3 *.flac *.ogg *.aif *.aiff)"));
    if (!f.isEmpty()) giveSound(f);
}
void InstrumentController::giveSound(const QString& pathOrUrl) {
    const QString path = pathOrUrl.startsWith(QStringLiteral("file:")) ? QUrl(pathOrUrl).toLocalFile() : pathOrUrl;
    auto& a = App::get();
    if (!path.isEmpty() && !SampleCache::instance().get(path)) { QMessageBox::warning(nullptr, QStringLiteral("Sound"), QStringLiteral("This file cannot be read as a sound.")); return; }
    {
        auto g = a.project().lock();
        Track* t = a.project().track(m_track);
        if (takesSound(t).isEmpty()) return;
        t->samplePath = path;
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Sound of an instrument"));
}

QString InstrumentController::bankPath() const {
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(m_track);
    return t && t->type == InstrumentType::SoundFont ? t->samplePath : QString();
}
QStringList InstrumentController::bankPresets() const {
    const QString path = bankPath();
    return path.isEmpty() ? QStringList() : soundbank::presets(path);
}
int InstrumentController::bankPreset() const {
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(m_track);
    return t ? t->bankPreset : 0;
}
void InstrumentController::setBankPreset(int preset) {
    const QStringList names = bankPresets();
    if (preset < 0 || preset >= names.size() || preset == bankPreset()) return;
    editBank(QStringLiteral("Preset: %1").arg(names[preset]), [&](Track& t) { t.bankPreset = preset; });
}
void InstrumentController::loadBankDialog() {
    const QString now = bankPath();
    const QString folder = now.isEmpty() ? QSettings().value(QStringLiteral("soundfont/folder")).toString() : QFileInfo(now).absolutePath();
    const QString f = QFileDialog::getOpenFileName(nullptr, QStringLiteral("Choose a SoundFont"), folder, QStringLiteral("Instruments (*.sf2 *.sf3 *.sfz)"));
    if (!f.isEmpty()) loadBank(f);
}
void InstrumentController::loadBank(const QString& pathOrUrl) {
    const QString path = pathOrUrl.startsWith(QStringLiteral("file:")) ? QUrl(pathOrUrl).toLocalFile() : pathOrUrl;
    QString error;
    if (!soundbank::isBank(path) || soundbank::presets(path, &error).isEmpty()) {
        QMessageBox::warning(nullptr, QStringLiteral("SoundFont"), error.isEmpty() ? QStringLiteral("This is not a SoundFont or an SFZ file.") : error);
        return;
    }
    QSettings().setValue(QStringLiteral("soundfont/folder"), QFileInfo(path).absolutePath());
    editBank(QStringLiteral("Load SoundFont"), [&](Track& t) {
        auto& p = App::get().project();
        if (t.name.startsWith(QStringLiteral("SoundFont")) || t.name.startsWith(QFileInfo(t.samplePath).completeBaseName().left(24)))
            t.name = p.uniqueTrackName(QFileInfo(path).completeBaseName().left(24), t.id);
        t.samplePath = path;
        t.bankPreset = 0;
    });
}
void InstrumentController::makeBank() {
    const QStringList files = QFileDialog::getOpenFileNames(nullptr, QStringLiteral("Choose the recordings: one note in each file"), QSettings().value(QStringLiteral("soundfont/recordings")).toString(),
                                                            QStringLiteral("Audio (*.wav *.mp3 *.flac *.ogg *.aif *.aiff)"));
    if (files.isEmpty()) return;
    QSettings().setValue(QStringLiteral("soundfont/recordings"), QFileInfo(files.first()).absolutePath());
    QString error;
    const QString file = own::fromRecordings(files, &error);
    if (file.isEmpty()) QMessageBox::warning(nullptr, QStringLiteral("SoundFont"), error);
    else loadBank(file);
}
void InstrumentController::editBank(const QString& label, const std::function<void(Track&)>& change) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Track* t = a.project().track(m_track);
        if (!t || t->type != InstrumentType::SoundFont) return;
        change(*t);
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(label);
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
        sampling::setSound(*c, path);
        if (c->name == QStringLiteral("Sampler")) c->name = a.project().uniqueTrackName(QFileInfo(path).completeBaseName(), c->id);
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Load sample"));
}

void InstrumentController::onParamEdited(const QString& id) {
    if (id == prefix() + QString::number(SamplerP::Slices)) {
        if (type() == QStringLiteral("sampler")) updateSlices();
    }
}

void InstrumentController::updateSlices() {
    auto& a = App::get();
    std::vector<float> pts;
    int mode;
    QString path;
    { auto g = a.project().lock(); const Track* c = a.project().track(m_track); if (!c) return; mode = int(c->params[SamplerP::Slices]); path = c->samplePath; pts = c->slicePoints; }
    if (mode == sampling::BY_HAND) { if (!pts.empty()) return; pts = { 0.f }; }     // the user places them
    else pts.clear();
    SamplePtr s = SampleCache::instance().get(path);
    if (s && mode > 0 && mode != sampling::BY_HAND) {
        if (mode == 4) pts = SampleCache::detectTransients(*s, 32);
        else { const int n = mode == 1 ? 4 : mode == 2 ? 8 : 16; for (int i = 0; i < n; ++i) pts.push_back(float(i) / n); }
    }
    { auto g = a.project().lock(); if (Track* c = a.project().track(m_track)) c->slicePoints = pts; }
}

void InstrumentController::slicesToLoop() {
    auto& a = App::get();
    QString path;
    double projectBpm;
    {
        auto g = a.project().lock();
        const Track* c = a.project().track(m_track);
        if (!c) return;
        path = c->samplePath;
        projectBpm = a.project().bpm;
        if (c->slicePoints.size() < 2) {
            g.unlock();
            QMessageBox::information(nullptr, QStringLiteral("Slicing"), QStringLiteral("Choose a slicing mode first (4, 8, 16 slices or Auto)."));
            return;
        }
    }
    // A loop is played back in its own rhythm; anything else, one slice per step
    const SamplePtr sound = SampleCache::instance().get(path);
    const double seconds = sound ? sound->seconds() : 0, bpm = sound ? analysis::loopTempo(*sound, projectBpm) : 0;
    const int clipId = a.clipForSection(m_track, true);
    {
        auto g = a.project().lock();
        const Track* c = a.project().track(m_track);
        Clip* clip = a.project().clip(clipId);
        Pattern* p = clip ? a.project().pattern(clip->patternId) : nullptr;
        if (!c || !p) return;
        const int root = int(c->params[SamplerP::RootKey]);
        p->notes = sampling::sliceNotes(c->slicePoints, seconds, bpm, root);
        int end = 0;
        for (const Note& note : p->notes) end = std::max(end, note.start + note.length);
        p->length = std::max(p->length, meter().roundUp(end - TICKS_PER_STEP / 2 + 1));
    }
    emit a.notesChanged(0);
    a.commit(QStringLiteral("Slices to clip"));
}

void InstrumentController::openPluginEditor() {
    if (auto* p = App::get().engine().trackPlugin(m_track)) p->showEditor();
    else QMessageBox::warning(nullptr, QStringLiteral("Plugin"), QStringLiteral("The plugin could not be loaded.\n%1").arg(App::get().engine().lastError()));
}

void InstrumentController::editSound(const QString& what) {
    auto& a = App::get();
    QString path;
    float start = 0, end = 1;
    {
        auto g = a.project().lock();
        const Track* t = a.project().track(m_track);
        if (!t || t->type != InstrumentType::Sampler) return;
        path = t->samplePath;
        start = t->params[SamplerP::Start];
        end = t->params[SamplerP::End];
    }
    const SamplePtr s = SampleCache::instance().get(path);
    if (!s) return;
    edit::NewSample out;
    QString label;
    std::pair<double, double> kept { 0, 1 };
    if (what == QStringLiteral("normalize")) {
        out = edit::normalize(*s);
        label = QStringLiteral("Normalize");
    } else {
        const bool crop = what == QStringLiteral("crop");
        label = crop ? QStringLiteral("Crop") : QStringLiteral("Remove the silence");
        if (crop) kept = { start, end }; else kept = edit::heardPart(*s);
        if (kept.first <= 0 && kept.second >= 1) {
            emit a.statusMessage(crop ? QStringLiteral("Move Start and End on the waveform first: crop keeps what is between them.") : QStringLiteral("There is no silence at the ends of this sound."));
            return;
        }
        out = edit::crop(*s, kept.first, kept.second);
    }
    QString err;
    const QString file = edit::save(*out, path, a.engine().recordingsDir(), &err);
    if (file.isEmpty()) { QMessageBox::warning(nullptr, label, err); return; }
    {
        auto g = a.project().lock();
        Track* t = a.project().track(m_track);
        if (!t || t->type != InstrumentType::Sampler) return;
        t->samplePath = file;
        // What was a place in the sound stays on the same place
        const double size = kept.second - kept.first;
        auto moved = [&](float v) { return float(std::clamp((v - kept.first) / size, 0.0, 1.0)); };
        auto& p = t->params;
        p[SamplerP::Start] = std::min(0.99f, moved(p[SamplerP::Start]));
        p[SamplerP::End] = std::max(0.01f, moved(p[SamplerP::End]));
        p[SamplerP::LoopStart] = std::min(0.99f, moved(p[SamplerP::LoopStart]));
        std::vector<float> slices;
        for (const float f : t->slicePoints) if (const float v = moved(f); v < 0.9999f && (slices.empty() || v > slices.back())) slices.push_back(v);
        t->slicePoints = slices;
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(label);
    emit a.statusMessage(QStringLiteral("%1: done on a copy, the original sound is unchanged.").arg(label));
}

void InstrumentController::findNote() {
    auto& a = App::get();
    QString path;
    { auto g = a.project().lock(); if (const Track* t = a.project().track(m_track)) path = t->samplePath; }
    const SamplePtr s = SampleCache::instance().get(path);
    if (!s) return;
    const double note = analysis::note(*s);
    if (note < 0) { emit a.statusMessage(QStringLiteral("No clear note was heard in this sound.")); return; }
    { auto g = a.project().lock(); sampling::tuneTo(a.project(), m_track, note); }
    a.notifyChanged(false);
    emit a.notesChanged(0);
    a.commit(QStringLiteral("Tune the sampler"));
    const int key = int(std::lround(note)), cents = int(std::lround((note - key) * 100));
    emit a.statusMessage(QStringLiteral("This sound plays %1%2. The sampler is tuned: every key plays its own note.")
                             .arg(noteName(key), cents ? QStringLiteral(" (%1%2 cents)").arg(cents > 0 ? QStringLiteral("+") : QString()).arg(cents) : QString()));
}

} // namespace halfstar

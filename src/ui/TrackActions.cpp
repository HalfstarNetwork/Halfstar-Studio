#include "TrackActions.h"
#include "audio/SoundBank.h"
#include "core/Finish.h"
#include "core/RoughMix.h"
#include "core/MixCheck.h"
#include "core/Bounce.h"
#include "core/Chains.h"
#include "core/Freeze.h"
#include "core/PluginOutputs.h"

#include <QApplication>
#include <QPainter>
#include "core/App.h"
#include "core/Groups.h"
#include "core/Layers.h"
#include "core/ProjectFiles.h"
#include "core/TrackFiles.h"
#include "core/NoteEdits.h"
#include "core/Modulation.h"
#include "core/OwnInstruments.h"
#include "core/Extensions.h"
#include "core/PluginManager.h"
#include "core/StepTools.h"
#include "core/Pads.h"
#include "core/Presets.h"
#include "core/Sampling.h"

#include <QColorDialog>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QProgressDialog>
#include <QMessageBox>
#include <QRegularExpression>
#include <QUrl>

namespace halfstar {

int paintTrackMarks(QPainter& p, int track, double right, double middle) {
    const auto& marks = Extensions::get().trackMarks;
    if (!marks) return 0;
    const QList<QColor> l = marks(track);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    double x = right - 4;
    for (const QColor& c : l) { p.setBrush(c); p.drawEllipse(QPointF(x, middle), 4, 4); x -= 10; }
    p.restore();
    return int(l.size()) * 10;
}


int defaultKey(int trackId) {
    auto& p = App::get().project();
    const Track* t = p.track(trackId);
    if (!t || !t->isInstrument()) return 60;
    switch (t->type) {
    case InstrumentType::Sampler: return t->params.size() > size_t(SamplerP::RootKey) ? int(t->params[SamplerP::RootKey]) : 60;
    case InstrumentType::DrumPads: return pads::keyOf(App::get().selectedPad());
    case InstrumentType::Bass808: return 24 + 12 + p.scaleRoot; // scale root, low octave
    default: return 60 + p.scaleRoot - (p.scaleRoot > 6 ? 12 : 0);
    }
}

QString trackKindLabel(const Track& t) {
    if (!t.frozen.isEmpty()) return QStringLiteral("Frozen");
    switch (t.kind) {
    case TrackKind::Audio: return QStringLiteral("Audio");
    case TrackKind::Bus: return t.outputOf ? QStringLiteral("Output") : t.group ? QStringLiteral("Group") : QStringLiteral("Bus");
    default: return t.type == InstrumentType::Vst3 ? t.pluginName : instrumentName(t.type);
    }
}

std::vector<float> initialParams(InstrumentType type) {
    std::vector<float> v = defaultValues(instrumentParams(type));
    const QString preset = PluginManager::instance().defaultPreset(nativeProvides(type));
    if (!preset.isEmpty()) presets::applyNamed(presets::kindFor(type), preset, v);
    return v;
}

int addTrack(TrackKind kind, InstrumentType type, const QString& name, const QString& samplePath, const QString& pluginPath,
             const presets::Preset* preset) {
    auto& a = App::get();
    int id;
    {
        auto g = a.project().lock();
        Track& t = a.project().addTrack(kind, type, name);
        if (kind == TrackKind::Instrument) t.params = preset ? defaultValues(instrumentParams(type)) : initialParams(type);
        if (preset) presets::apply(*preset, t.params);
        t.samplePath = samplePath;
        // Ready to play: an empty grid says nothing to a beginner
        if (type == InstrumentType::DrumPads) if (const auto kits = pads::kits(); !kits.isEmpty()) pads::loadKit(t, kits.front().plugin);
        if (!pluginPath.isEmpty()) { t.pluginPath = pluginPath; t.pluginName = name; }
        id = t.id;
    }
    a.notifyChanged(true);
    a.selectTrack(id);
    a.commit(QStringLiteral("Add %1").arg(name));
    return id;
}

static QString localPath(const QString& item) {
    return item.startsWith(QStringLiteral("file:")) ? QUrl(item).toLocalFile() : item;
}

bool isSoundItem(const QString& item) {
    static const QStringList ext = { "wav", "mp3", "flac", "ogg", "aif", "aiff" };
    return ext.contains(QFileInfo(localPath(item)).suffix().toLower());
}

bool isBankItem(const QString& item) { return soundbank::isBank(localPath(item)); }

bool isInstrumentItem(const QString& item) {
    return isBankItem(item) || item.startsWith(QStringLiteral("native:")) || item.startsWith(QStringLiteral("preset:")) || item.startsWith(QStringLiteral("vst3:"));
}

bool isEffectItem(const QString& item) { return item.startsWith(QStringLiteral("effect:")) || item.startsWith(QStringLiteral("vst3fx:")); }

int addEffectToTrack(int trackId, const QString& item) {
    auto& a = App::get();
    EffectSlot e;
    QString label;
    if (item.startsWith(QStringLiteral("vst3fx:"))) {
        e.type = EffectType::Vst3;
        e.pluginPath = item.mid(7).section(QLatin1Char('|'), 0, 0);
        e.pluginName = label = item.section(QLatin1Char('|'), 1);
    } else {
        e.type = effectForFeature(item);
        e.params = defaultValues(effectParams(e.type));
        label = effectName(e.type);
        if (e.params.empty()) return 0;
        const QString preset = PluginManager::instance().defaultPreset(nativeProvides(e.type));
        if (!preset.isEmpty()) presets::applyNamed(presets::kindFor(e.type), preset, e.params);
    }
    {
        auto g = a.project().lock();
        Track* t = a.project().track(trackId);
        if (!t) return 0;
        if (t->effects.size() >= MAX_EFFECTS_PER_TRACK) {
            emit a.statusMessage(QStringLiteral("“%1” already has %2 effects.").arg(t->name).arg(MAX_EFFECTS_PER_TRACK));
            return 0;
        }
        chains::tuneToProject(e, a.project());
        e.uid = a.project().newId();
        t->effects.push_back(e);
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Add %1").arg(label));
    a.selectTrack(trackId);
    emit a.effectAdded(trackId, e.uid);
    return e.uid;
}

void setPadSound(int trackId, int pad, const QString& item) {
    auto& a = App::get();
    const QString file = localPath(item);
    QString err;
    if (!file.isEmpty() && !SampleCache::instance().get(file, &err)) { emit a.statusMessage(err); return; }
    {
        auto g = a.project().lock();
        Track* t = a.project().track(trackId);
        if (!t || !pads::is(*t)) return;
        pads::setSound(*t, pad, file);
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.selectTrack(trackId);
    a.selectPad(pad);
    a.commit(file.isEmpty() ? QStringLiteral("Empty the pad") : QStringLiteral("Sound of a pad"));
}

void setPadSounds(int trackId, int pad, const QStringList& items, const QString& label) {
    auto& a = App::get();
    QStringList files, known;
    { auto g = a.project().lock(); if (const Track* t = a.project().track(trackId)) known = pads::sounds(*t, pad); }
    for (const QString& item : items) {
        const QString file = localPath(item);
        QString err;
        // Those it has already stay, even if their file is missing today
        if (known.contains(file) || SampleCache::instance().get(file, &err)) files << file;
        else emit a.statusMessage(err);
    }
    {
        auto g = a.project().lock();
        Track* t = a.project().track(trackId);
        if (!t || !pads::is(*t) || files == pads::sounds(*t, pad)) return;
        pads::setSounds(*t, pad, files);
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(label);
}

// Returns the copy, 0 when it cannot be copied
static int copyTrack(Project& p, int trackId) {
    if (!p.track(trackId) || trackId == MASTER_ID) return 0;
    int at = p.trackIndex(trackId) + 1;
    const auto buses = outputs::of(p, trackId);     // the outputs of a plugin are copied after it
    for (const int b : buses) at = std::max(at, p.trackIndex(b) + 1);
    const auto duplicate = [&p](int trackId, int at, int from) {      // from: the instrument of a copied output
        Track copy = *p.track(trackId);
        copy.id = p.newId();
        copy.name = p.uniqueTrackName(copy.name);
        if (from) copy.outputOf = from;
        copy.automation.clear();
        // Where its settings are now: what moves them is copied too
        std::vector<std::pair<QString, QString>> places { { QStringLiteral("tr/%1/").arg(trackId), QStringLiteral("tr/%1/").arg(copy.id) } };
        for (auto& e : copy.effects) {
            const QString from = QStringLiteral("fx/%1/%2/").arg(trackId).arg(e.uid);
            e.uid = p.newId();
            places.push_back({ from, QStringLiteral("fx/%1/%2/").arg(copy.id).arg(e.uid) });
        }
        for (auto& s : copy.noteEffects) {
            const QString from = QStringLiteral("nf/%1/%2/").arg(trackId).arg(s.uid);
            s.uid = p.newId();
            places.push_back({ from, QStringLiteral("nf/%1/%2/").arg(copy.id).arg(s.uid) });
        }
        const int id = p.insertTrack(at, copy);
        for (const auto& [from, to] : places) modulation::copyLinks(p, from, to);
        return id;
    };
    const int id = duplicate(trackId, at, 0);
    for (const int b : buses) duplicate(b, ++at, id);
    return id;
}

int duplicateTrack(int trackId) {
    auto& a = App::get();
    a.engine().storePluginStates();     // the copy sounds as the original does now
    int id;
    { auto g = a.project().lock(); id = copyTrack(a.project(), trackId); }
    if (!id) return 0;
    a.notifyChanged(true);
    a.selectTracks({ id }, id);
    a.commit(QStringLiteral("Duplicate track"));
    return id;
}

void duplicateTracks(const std::vector<int>& tracks) {
    auto& a = App::get();
    a.engine().storePluginStates();
    std::set<int> made;
    { auto g = a.project().lock(); for (const int t : tracks) if (const int id = copyTrack(a.project(), t)) made.insert(id); }
    if (made.empty()) return;
    a.notifyChanged(true);
    a.selectTracks(made);
    a.commit(QStringLiteral("Duplicate %1 tracks").arg(made.size()));
}

void deleteTracks(const std::vector<int>& tracks) {
    auto& a = App::get();
    int next = a.selectedTrack();
    {
        auto g = a.project().lock();
        Project& p = a.project();
        size_t at = p.tracks.size();
        for (const int t : tracks) {
            if (const int i = p.trackIndex(t); t == MASTER_ID || i < 0) continue;
            else at = std::min(at, size_t(i));
            p.removeTrack(t);
        }
        // The one that takes its place is selected
        if (!p.track(next)) next = p.tracks.empty() ? MASTER_ID : p.tracks[std::min(at, p.tracks.size() - 1)].id;
    }
    a.selectTracks({ next }, next);
    a.notifyChanged(true);
    a.commit(tracks.size() == 1 ? QStringLiteral("Delete track") : QStringLiteral("Delete %1 tracks").arg(tracks.size()));
}

int dropOnTrack(int trackId, const QString& item) {
    auto& a = App::get();
    InstrumentType type = InstrumentType::Sampler;
    QString name, sample, plugin;
    std::optional<presets::Preset> preset;
    if (isEffectItem(item)) return trackId ? addEffectToTrack(trackId, item) : 0;
    if (isSoundItem(item)) {
        sample = localPath(item);
        name = QFileInfo(sample).completeBaseName().left(24);
    } else if (isBankItem(item)) {
        sample = localPath(item);
        type = InstrumentType::SoundFont;
        name = QFileInfo(sample).completeBaseName().left(24);
    } else if (item == QStringLiteral("native:SoundFont")) {
        type = InstrumentType::SoundFont;
        name = instrumentName(type);
    } else if (item.startsWith(QStringLiteral("preset:"))) {
        // "preset:<instrument>|<preset>"
        const QString kind = item.mid(7).section(QLatin1Char('|'), 0, 0);
        preset = presets::find(kind, item.section(QLatin1Char('|'), 1));
        if (!preset) return 0;
        type = instrumentForFeature(QStringLiteral("instrument:") + kind);
        name = preset->name;
    } else if (item == QStringLiteral("native:Sampler")) {
        name = instrumentName(type);
    } else if (item == QStringLiteral("native:Drum pads")) {
        type = InstrumentType::DrumPads;
        name = instrumentName(type);
    } else if (item.startsWith(QStringLiteral("native:"))) {
        type = instrumentForFeature(QStringLiteral("instrument:") + item.mid(7));
        name = instrumentName(type);
    } else if (item.startsWith(QStringLiteral("vst3:"))) {
        type = InstrumentType::Vst3;
        const QStringList parts = item.mid(5).split(QLatin1Char('|'));
        plugin = parts.value(0);
        name = parts.value(1, QFileInfo(plugin).completeBaseName());
    } else {
        return 0;
    }
    if (!trackId) return addTrack(TrackKind::Instrument, type, name, sample, plugin, preset ? &*preset : nullptr);

    {
        auto g = a.project().lock();
        Track* t = a.project().track(trackId);
        if (!t || !t->isInstrument()) return 0;
        // A sound goes on a pad: the first free one, or the one being edited
        if (pads::is(*t) && type == InstrumentType::Sampler && !sample.isEmpty()) {
            const int free = pads::firstFree(*t), pad = free < 0 ? a.selectedPad() : free;
            g.unlock();
            setPadSound(trackId, pad, sample);
            return trackId;
        }
        // An instrument that is made of a sound takes the new one and stays
        if (const auto* plugin = isNative(t->type) ? PluginManager::instance().provider(nativeProvides(t->type)) : nullptr;
            plugin && !plugin->file.isEmpty() && type == InstrumentType::Sampler && !sample.isEmpty()) {
            t->samplePath = sample;
            ++a.project().structureVersion;
            g.unlock();
            a.notifyChanged(true);
            a.selectTrack(trackId);
            a.commit(QStringLiteral("Sound of an instrument"));
            return trackId;
        }
        // A name given by what the track played before changes with it ("Kick 2" counts as "Kick")
        static const QRegularExpression number(QStringLiteral("\\s+\\d+$"));
        auto automatic = [&](const QString& n) {
            return presets::find(presets::kindFor(t->type), n).has_value() || n == instrumentName(t->type) || n == t->pluginName ||
                   n == QFileInfo(t->samplePath).completeBaseName().left(24);
        };
        const bool keepName = !automatic(t->name) && !automatic(QString(t->name).remove(number));
        if (t->type != type || t->pluginPath != plugin) {
            // another instrument: fresh settings for it, the clips stay
            t->type = type;
            t->params = initialParams(type);
            t->padSamples.clear();
            t->padMore.clear();
            if (type == InstrumentType::DrumPads) if (const auto kits = pads::kits(); !kits.isEmpty()) pads::loadKit(*t, kits.front().plugin);
            t->pluginState.clear();     // it means nothing to another plugin
            while (!t->exposed.empty()) a.project().removePluginParam(QStringLiteral("tr/%1/v/%2").arg(trackId).arg(t->exposed.back().id));
            a.project().dropLinks(QStringLiteral("tr/%1/p/").arg(trackId));
        }
        if (preset) {
            t->params = defaultValues(instrumentParams(type));
            presets::apply(*preset, t->params);
        }
        sampling::setSound(*t, sample);
        t->bankPreset = 0;
        t->pluginPath = plugin;
        t->pluginName = plugin.isEmpty() ? QString() : name;
        if (!keepName) t->name = a.project().uniqueTrackName(name, trackId);
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.selectTrack(trackId);
    a.commit(QStringLiteral("Replace instrument with %1").arg(name));
    return trackId;
}

void saveTrack(int trackId) {
    auto& a = App::get();
    QString name;
    { auto g = a.project().lock(); if (const Track* t = a.project().track(trackId); t && trackId != MASTER_ID) name = t->name; }
    if (name.isEmpty()) return;
    const QString title = QStringLiteral("Save track for other songs");
    bool ok = false;
    name = QInputDialog::getText(nullptr, title, QStringLiteral("The instrument, the effects and their settings, without the clips.\nFind it in any song: Add track › My tracks.\n\nName:"), QLineEdit::Normal, name, &ok).trimmed();
    if (!ok || name.isEmpty()) return;
    if (trackfiles::exists(name) && QMessageBox::question(nullptr, title, QStringLiteral("You already have a track called “%1”. Replace it?").arg(name)) != QMessageBox::Yes) return;
    a.engine().storePluginStates();
    QString error;
    if (!trackfiles::save(a.project(), trackId, name, &error)) { QMessageBox::warning(nullptr, title, error); return; }
    emit a.statusMessage(QStringLiteral("“%1” is saved. Find it in any song: Add track › My tracks.").arg(name));
}

int addSavedTrack(const QString& name) {
    auto& a = App::get();
    Project from;
    QString error;
    if (!trackfiles::load(name, from, &error)) { emit a.statusMessage(QStringLiteral("“%1” could not be opened: %2").arg(name, error)); return 0; }
    const auto lost = files::missing(from);
    int id = 0;
    { auto g = a.project().lock(); id = trackfiles::add(a.project(), from); }
    if (!id) return 0;
    a.notifyChanged(true);
    a.selectTrack(id);
    a.commit(QStringLiteral("Add %1").arg(name));
    if (!lost.isEmpty()) emit a.statusMessage(QStringLiteral("%1 of its sounds could not be found.").arg(lost.size()));
    return id;
}

static void addSavedTracks(QMenu* menu) {
    const QStringList names = trackfiles::list();
    if (names.isEmpty()) return;
    menu->addSeparator();
    auto* mine = menu->addMenu(QStringLiteral("My tracks"));
    for (const QString& n : names) mine->addAction(menuText(n), [n] { addSavedTrack(n); });
    mine->addSeparator();
    auto* gone = mine->addMenu(QStringLiteral("Delete"));
    for (const QString& n : names) gone->addAction(menuText(n), [n] {
        if (QMessageBox::question(nullptr, QStringLiteral("Delete a track"), QStringLiteral("Move “%1” to the recycle bin? Songs that use it are not changed.").arg(n)) == QMessageBox::Yes) trackfiles::trash(n);
    });
    mine->addAction(QStringLiteral("Show the folder"), [] { QDesktopServices::openUrl(QUrl::fromLocalFile(trackfiles::folder())); });
}

void fillAddTrackMenu(QMenu* menu) {
    menu->addAction(QStringLiteral("Sampler (drop a sound on it)"), [] { addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Sampler")); });
    menu->addAction(QStringLiteral("Drum pads (sixteen sounds on one track)"), [] { addTrack(TrackKind::Instrument, InstrumentType::DrumPads, QStringLiteral("Drums")); });
    menu->addAction(QStringLiteral("SoundFont (.sf2 and .sfz files)"), [] { addTrack(TrackKind::Instrument, InstrumentType::SoundFont, QStringLiteral("SoundFont")); });
    // Every native instrument, from the enabled plugins
    for (const InstrumentType t : nativeInstruments())
        menu->addAction(QStringLiteral("Halfstar ") + instrumentName(t), [t] { addTrack(TrackKind::Instrument, t, instrumentName(t)); });
    menu->addSeparator();
    menu->addAction(QStringLiteral("Audio track (recording, loops)"), [] { addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Audio")); });
    menu->addAction(QStringLiteral("Bus (shared effects, groups)"), [] { addTrack(TrackKind::Bus, InstrumentType::Sampler, QStringLiteral("Bus")); });
    addSavedTracks(menu);
    menu->addSeparator();
    menu->addAction(QStringLiteral("Installed instrument, VST3 or VST2… (Browser › Plugins)"), [] {
        emit App::get().statusMessage(QStringLiteral("Open the Browser's \"Plugins\" tab and double-click an instrument."));
    });
}

static void editTrack(int id, const QString& label, const std::function<void(Track&)>& fn, bool structural = false) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Track* t = a.project().track(id);
        if (!t) return;
        fn(*t);
        if (structural) ++a.project().structureVersion;
    }
    a.notifyChanged(structural);
    a.commit(label);
}

void renameTrack(int trackId) {
    auto& a = App::get();
    QString name;
    {
        auto g = a.project().lock();
        const Track* t = trackId == MASTER_ID ? nullptr : a.project().track(trackId);
        if (!t) return;
        name = t->name;
    }
    bool ok = false;
    const QString wanted = QInputDialog::getText(nullptr, QStringLiteral("Rename track"), QStringLiteral("Name:"), QLineEdit::Normal, name, &ok).trimmed();
    if (!ok || wanted.isEmpty() || wanted == name) return;
    QString given;
    { auto g = a.project().lock(); given = a.project().uniqueTrackName(wanted, trackId); }
    editTrack(trackId, QStringLiteral("Rename track"), [given](Track& t) { t.name = given; });
    if (given != wanted) emit a.statusMessage(QStringLiteral("Another track is called “%1”: this one is now “%2”.").arg(wanted, given));
}

// Renders something while the window shows how far it is
static bool render(const QString& doing, const std::function<bool(const std::function<bool(double)>&)>& work) {
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = work([&](double done) {
        emit App::get().statusMessage(QStringLiteral("%1… %2 %").arg(doing).arg(int(done * 100)));
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        return true;
    });
    QApplication::restoreOverrideCursor();
    return ok;
}

static QString trackName(int id) {
    auto& a = App::get();
    auto g = a.project().lock();
    const Track* t = a.project().track(id);
    return t ? t->name : QString();
}

void freezeTrack(int trackId) {
    const QString name = trackName(trackId);
    QString error;
    const bool ok = render(QStringLiteral("Freezing %1").arg(name), [&](const auto& progress) { return freeze::track(trackId, progress, &error); });
    emit App::get().statusMessage(ok ? QStringLiteral("%1 is frozen. Its fader, pan and sends still work; any other change unfreezes it.").arg(name)
                                     : QStringLiteral("%1 could not be frozen. %2").arg(name, error));
}

void sampleInstrument(int trackId, bool detailed) {
    const QString name = trackName(trackId);
    QString error, file;
    // It can take a minute with a heavy plugin: it says how far it is, and can be given up
    QProgressDialog dialog(QStringLiteral("Recording the notes of %1…").arg(name), QStringLiteral("Cancel"), 0, 100, QApplication::activeWindow());
    dialog.setWindowTitle(QStringLiteral("Sample this instrument"));
    dialog.setWindowModality(Qt::ApplicationModal);
    dialog.setMinimumDuration(600);
    file = own::sample(trackId, detailed ? own::detailed() : own::light(), [&](double done) {
        dialog.setValue(std::min(99, int(done * 100)));
        QCoreApplication::processEvents();
        return !dialog.wasCanceled();
    }, &error);
    const bool cancelled = dialog.wasCanceled();
    dialog.reset();
    auto& a = App::get();
    if (cancelled && file.isEmpty()) { emit a.statusMessage(QStringLiteral("%1 was not sampled: nothing was kept.").arg(name)); return; }
    if (file.isEmpty()) { emit a.statusMessage(QStringLiteral("%1 could not be sampled. %2").arg(name, error)); return; }
    {
        auto g = a.project().lock();
        Project& p = a.project();
        const Track* from = p.track(trackId);
        const float volume = from ? from->volume : 0.8f;
        const int index = p.trackIndex(trackId), below = index >= 0 && index + 1 < int(p.tracks.size()) ? p.tracks[size_t(index) + 1].id : 0;
        Track& t = p.addTrack(TrackKind::Instrument, InstrumentType::SoundFont, p.uniqueTrackName(QFileInfo(file).completeBaseName().left(24)));
        t.samplePath = file;
        t.volume = volume;
        t.params[BankP::Gain] = 6.02f;      // as loud as the original
        if (const int id = t.id; below) groups::move(p, id, below);
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Sample %1").arg(name));
    emit a.statusMessage(QStringLiteral("%1 is now an instrument of its own, on a new track. Its file is in %2.").arg(name, QDir::toNativeSeparators(QFileInfo(file).absolutePath())));
}

bool checkMix(std::vector<mixcheck::Finding>& found) {
    QString error;
    const bool ok = render(QStringLiteral("Listening to the mix"), [&](const auto& progress) { return mixcheck::run(progress, found, &error); });
    emit App::get().statusMessage(ok ? QStringLiteral("The mix was checked.") : QStringLiteral("The mix could not be checked. %1").arg(error));
    return ok;
}

bool finishSong(const finish::Goal& goal, finish::Report& report, QString& error) {
    auto& a = App::get();
    if (!render(QStringLiteral("Listening to the song"), [&](const auto& progress) { return finish::run(goal, progress, report, &error); })) {
        emit a.statusMessage(QStringLiteral("The master was left as it was. %1").arg(error));
        return false;
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Finish the song"));
    emit a.statusMessage(QStringLiteral("The song is finished: its EQ and its limiter are on the Master. Undo gives yours back."));
    return true;
}

void roughMix() {
    auto& a = App::get();
    QString error;
    int moved = -1;
    render(QStringLiteral("Listening to every track"), [&](const auto& progress) { moved = roughmix::apply(progress, &error); return moved >= 0; });
    if (moved < 0) { emit a.statusMessage(QStringLiteral("The mix was left as it was. %1").arg(error)); return; }
    if (!moved) { emit a.statusMessage(QStringLiteral("Nothing to move: no track is heard, or they are all in their place.")); return; }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Rough mix"));
    emit a.statusMessage(QStringLiteral("%1 faders were moved. It is a place to start from: trust your ears for the rest. Undo gives yours back.").arg(moved));
}

void bounceTrack(int trackId) {
    const QString name = trackName(trackId);
    QString error;
    const bool ok = render(QStringLiteral("Bouncing %1").arg(name), [&](const auto& progress) { return bounce::track(trackId, progress, &error) != 0; });
    emit App::get().statusMessage(ok ? QStringLiteral("%1 is now a recording too, on a track of its own. The original is muted.").arg(name)
                                     : QStringLiteral("%1 could not be bounced. %2").arg(name, error));
}

void toggleSolo(int trackId, bool only) {
    auto& a = App::get();
    const auto ids = a.tracksWith(trackId);
    {
        auto g = a.project().lock();
        Track* t = a.project().track(trackId);
        if (!t) return;
        const auto among = [&](const Track& o) { return std::find(ids.begin(), ids.end(), o.id) != ids.end(); };
        const bool alone = t->solo && std::none_of(a.project().tracks.begin(), a.project().tracks.end(), [&](const Track& o) { return !among(o) && o.solo; });
        const bool on = only ? !alone : !t->solo;
        for (Track& o : a.project().tracks) {
            if (among(o)) o.solo = on;
            else if (only) o.solo = false;
        }
    }
    emit a.projectChanged();
    a.commit(QStringLiteral("Solo"));
}

void setMute(int trackId, bool on) {
    auto& a = App::get();
    const auto ids = a.tracksWith(trackId);
    { auto g = a.project().lock(); for (const int id : ids) if (Track* t = a.project().track(id)) t->muted = on; }
    emit a.projectChanged();
    a.commit(QStringLiteral("Mute"));
}

void toggleMute(int trackId) {
    bool on;
    { auto g = App::get().project().lock(); const Track* t = App::get().project().track(trackId); if (!t) return; on = !t->muted; }
    setMute(trackId, on);
}

void togglePadMute(int trackId, int pad) {
    auto& a = App::get();
    { auto g = a.project().lock(); Track* t = a.project().track(trackId); if (!t) return; pads::setMuted(*t, pad, !pads::muted(*t, pad)); }
    emit a.projectChanged();
    a.commit(QStringLiteral("Mute a pad"));
}

void togglePadSolo(int trackId, int pad, bool only) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Track* t = a.project().track(trackId);
        if (!t) return;
        bool alone = pads::solo(*t, pad);
        for (int i = 0; i < pads::COUNT; ++i) alone &= i == pad || !pads::solo(*t, i);
        pads::setSolo(*t, pad, only ? !alone : !pads::solo(*t, pad), only);
    }
    emit a.projectChanged();
    a.commit(QStringLiteral("Solo of a pad"));
}

void clearMutes() {
    auto& a = App::get();
    int count = 0;
    {
        auto g = a.project().lock();
        for (Track& t : a.project().tracks) {
            count += t.muted || t.solo;
            t.muted = t.solo = false;
            for (PadMore& m : t.padMore) { count += m.muted || m.solo; m.muted = m.solo = false; }
        }
    }
    if (!count) { emit a.statusMessage(QStringLiteral("Every track is already heard.")); return; }
    emit a.projectChanged();
    a.commit(QStringLiteral("Hear every track"));
    emit a.statusMessage(QStringLiteral("Every track is heard again."));
}

void bounceClip(int clipId) {
    QString error;
    const bool ok = render(QStringLiteral("Bouncing the clip"), [&](const auto& progress) { return bounce::clip(clipId, progress, &error) != 0; });
    emit App::get().statusMessage(ok ? QStringLiteral("The clip is now a recording too, on the track below. The original is muted.")
                                     : QStringLiteral("The clip could not be bounced. %1").arg(error));
}

void writePluginNotes(int trackId, int clipId) {
    const QString name = trackName(trackId);
    QString error;
    const bool ok = render(QStringLiteral("Listening to %1").arg(name), [&](const auto& progress) { return bounce::notes(trackId, clipId, progress, &error) != 0; });
    emit App::get().statusMessage(ok ? QStringLiteral("The notes that %1 plays are in a clip, on a track below: choose its instrument. The original is muted.").arg(name)
                                     : QStringLiteral("The notes of %1 could not be written. %2").arg(name, error));
}

void moveTrack(int trackId, int beforeId) {
    auto& a = App::get();
    const auto ids = a.tracksWith(trackId);
    {
        auto g = a.project().lock();
        auto& p = a.project();
        if (ids.size() > 1) {
            // In the same order, before the first one that stays. What is in a group that moves goes with it
            const auto goes = [&](int id) {
                const auto up = groups::parents(p, id);
                return std::find(ids.begin(), ids.end(), id) != ids.end() || std::any_of(up.begin(), up.end(), [&](int g) { return std::find(ids.begin(), ids.end(), g) != ids.end(); });
            };
            for (size_t i = size_t(std::max(0, p.trackIndex(beforeId))); beforeId && goes(beforeId);) beforeId = ++i < p.tracks.size() ? p.tracks[i].id : 0;
            for (const int id : ids) {
                const auto up = groups::parents(p, id);
                if (std::none_of(up.begin(), up.end(), [&](int g) { return std::find(ids.begin(), ids.end(), g) != ids.end(); })) groups::move(p, id, beforeId);
            }
        } else {
            const int from = p.trackIndex(trackId), to = beforeId ? p.trackIndex(beforeId) : int(p.tracks.size());
            if (from < 0 || to == from || to == from + 1) return; // already there
            groups::move(p, trackId, beforeId);
        }
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Move track"));
}

static void editGroups(const QString& label, const std::function<void(Project&)>& fn) {
    auto& a = App::get();
    { auto g = a.project().lock(); fn(a.project()); }
    a.notifyChanged(true);
    a.commit(label);
}

void groupTrack(int trackId) {
    int id = 0;
    const auto ids = App::get().tracksWith(trackId);
    editGroups(QStringLiteral("Group tracks"), [&](Project& p) { id = groups::create(p, ids); });
    if (id) App::get().selectTrack(id);
}

void foldGroup(int trackId, bool folded) {
    editGroups(folded ? QStringLiteral("Fold group") : QStringLiteral("Unfold group"), [&](Project& p) { if (Track* t = p.track(trackId); t && t->group) t->folded = folded; });
}

static void addGroupActions(QMenu& m, int trackId) {
    auto& a = App::get();
    auto g = a.project().lock();
    const Project& p = a.project();
    const Track* t = p.track(trackId);
    if (t->group) {
        m.addAction(t->folded ? QStringLiteral("Unfold") : QStringLiteral("Fold"), [trackId, folded = !t->folded] { foldGroup(trackId, folded); });
        m.addAction(QStringLiteral("Ungroup"), [trackId] { editGroups(QStringLiteral("Ungroup"), [&](Project& p) { groups::dissolve(p, trackId); }); });
    }
    QMenu* sub = m.addMenu(QStringLiteral("Group"));
    sub->addAction(QStringLiteral("New group with this track"), [trackId] { groupTrack(trackId); });
    const int own = groups::groupOf(p, trackId);
    const auto inside = groups::members(p, trackId);
    bool first = true;
    for (const Track& o : p.tracks) {
        if (!o.group || o.id == trackId || std::find(inside.begin(), inside.end(), o.id) != inside.end()) continue;
        if (first) sub->addSeparator();
        first = false;
        QAction* act = sub->addAction(menuText(o.name), [trackId, group = o.id] { editGroups(QStringLiteral("Move to a group"), [&](Project& p) { groups::join(p, trackId, group); }); });
        act->setCheckable(true);
        act->setChecked(o.id == own);
    }
    if (own) {
        sub->addSeparator();
        sub->addAction(QStringLiteral("Leave the group"), [trackId] { editGroups(QStringLiteral("Leave the group"), [&](Project& p) { groups::leave(p, trackId); }); });
    }
}

int addLayer(int trackId, InstrumentType type) {
    int id = 0;
    editGroups(QStringLiteral("Add a layer"), [&](Project& p) {
        id = layers::add(p, trackId, type, instrumentName(type));
        if (!id) return;
        Track& t = *p.track(id);
        t.params = initialParams(type);
        if (type == InstrumentType::DrumPads) if (const auto kits = pads::kits(); !kits.isEmpty()) pads::loadKit(t, kits.front().plugin);
    });
    if (id) App::get().openInstrument(id);
    return id;
}

void setNotesFrom(int trackId, int from) {
    editGroups(from ? QStringLiteral("Play the notes of another track") : QStringLiteral("Play its own notes only"), [&](Project& p) { layers::follow(p, trackId, from); });
}

static void fillLayerMenu(QMenu& m, int trackId) {
    auto& a = App::get();
    auto g = a.project().lock();
    const Project& p = a.project();
    const Track* t = p.track(trackId);
    if (!t || !t->isInstrument()) return;
    const auto go = [&](int id) { m.addAction(QStringLiteral("Go to %1").arg(menuText(p.track(id)->name)), [id] { App::get().openInstrument(id); }); };
    const int from = layers::source(p, trackId);
    if (from && p.track(from)) {
        go(from);
        m.addAction(QStringLiteral("Give it its own copy of the notes"), [trackId] {
            int clips = 0;
            editGroups(QStringLiteral("Own copy of the notes"), [&](Project& p) { clips = layers::takeNotes(p, trackId, false); });
            emit App::get().statusMessage(QStringLiteral("%1 clip%2 copied: the two tracks no longer follow each other.").arg(clips).arg(clips == 1 ? "" : "s"));
        });
        m.addAction(QStringLiteral("Stop playing the notes of %1").arg(menuText(p.track(from)->name)), [trackId] { setNotesFrom(trackId, 0); });
        m.addSeparator();
    } else if (const auto own = layers::of(p, trackId); !own.empty()) {
        for (const int id : own) go(id);
        m.addSeparator();
    }
    auto* add = m.addMenu(QStringLiteral("Add an instrument on the same notes"));
    for (const InstrumentType type : nativeInstruments()) add->addAction(instrumentName(type), [trackId, type] { addLayer(trackId, type); });
    add->addSeparator();
    for (const InstrumentType type : { InstrumentType::Sampler, InstrumentType::SoundFont }) add->addAction(instrumentName(type), [trackId, type] { addLayer(trackId, type); });
    auto* play = m.addMenu(QStringLiteral("Play the notes of"));
    for (const Track& o : p.tracks) {
        if (!layers::canFollow(p, trackId, o.id)) continue;
        QAction* act = play->addAction(menuText(o.name), [trackId, id = o.id] { setNotesFrom(trackId, id); });
        act->setCheckable(true);
        act->setChecked(o.id == from);
    }
    play->setEnabled(!play->isEmpty());
}

void showLayerMenu(int trackId, const QPoint& globalPos) {
    QMenu m;
    fillLayerMenu(m, trackId);
    if (!m.isEmpty()) m.exec(globalPos);
}

static void fillMachineMenu(QMenu& m, int trackId) {
    QString now;
    int channel = 1;
    {
        auto g = App::get().project().lock();
        if (const Track* t = App::get().project().track(trackId)) { now = t->machine; channel = t->machineChannel; }
    }
    const auto entry = [&](QMenu& menu, const QString& label, const QString& port, int ch) {
        QAction* act = menu.addAction(label, [trackId, port, ch] {
            auto& a = App::get();
            editTrack(trackId, QStringLiteral("Machine of the track"), [&](Track& t) { t.machine = port; t.machineChannel = ch; });
            if (!port.isEmpty()) emit a.statusMessage(QStringLiteral("%1 plays the notes of this track. To have its sound in the song, record it on an audio track.").arg(port));
        });
        act->setCheckable(true);
        act->setChecked(port == now && (port.isEmpty() || ch == channel));
    };
    entry(m, QStringLiteral("The instrument of the track"), {}, 1);
    m.addSeparator();
    QStringList ports = Extensions::get().machines ? Extensions::get().machines() : QStringList();
    if (!now.isEmpty() && !ports.contains(now)) ports << now;       // it is not plugged in, and keeps its place
    for (const QString& port : ports) {
        QMenu* channels = m.addMenu(menuText(port));
        for (int ch = 1; ch <= 16; ++ch) entry(*channels, QStringLiteral("Channel %1").arg(ch), port, ch);
        if (port == now) channels->menuAction()->setText(QStringLiteral("%1  (channel %2)").arg(menuText(port)).arg(channel));
    }
    if (ports.isEmpty()) m.addAction(QStringLiteral("No synth or drum machine is plugged in"))->setEnabled(false);
}

void showMachineMenu(int trackId, const QPoint& globalPos) {
    QMenu m;
    fillMachineMenu(m, trackId);
    m.exec(globalPos);
}

// What a track is recorded from: a microphone, an input of the sound card, or what the studio plays itself
static void addInputActions(QMenu& m, int trackId, int now, int source) {
    auto* menu = m.addMenu(QStringLiteral("Record from"));
    const auto choice = [&](QMenu* menu, const QString& label, int input, int from) {
        auto* act = menu->addAction(label, [trackId, input, from] {
            editTrack(trackId, QStringLiteral("Input of the track"), [input, from](Track& t) { t.input = input; t.source = from; });
            App::get().engine().refreshInputs();
        });
        act->setCheckable(true);
        act->setChecked(from == source && (from || input == now));
    };
    const auto entry = [&](const QString& label, int input) { choice(menu, label, input, 0); };
    entry(QStringLiteral("The microphone"), 0);
    menu->addSeparator();
    const int count = std::max(App::get().engine().inputCount(), now > 0 ? now : now < 0 ? 1 - now : 0);
    for (int i = 1; i <= count; ++i) entry(QStringLiteral("Input %1").arg(i), i);
    menu->addSeparator();
    for (int i = 1; i < count; i += 2) entry(QStringLiteral("Inputs %1 and %2, in stereo").arg(i).arg(i + 1), -i);
    menu->addSeparator();
    choice(menu, QStringLiteral("The song, as it plays"), now, Track::THE_SONG);
    choice(menu, QStringLiteral("The song, with the effects of the master"), now, Track::THE_MASTER);
    std::vector<std::pair<int, QString>> others;
    {
        auto& p = App::get().project();
        auto g = p.lock();
        for (const Track& t : p.tracks) if (t.id != trackId && t.machine.isEmpty()) others.push_back({ t.id, t.name });
    }
    if (others.empty()) return;
    auto* tracks = menu->addMenu(QStringLiteral("A track"));
    for (const auto& [id, name] : others) choice(tracks, menuText(name), now, id);
}

QString sourceName(const Project& p, const Track& t) {
    if (t.source == Track::THE_SONG || t.source == Track::THE_MASTER) return QStringLiteral("the song");
    const Track* from = t.source > 0 ? p.track(t.source) : nullptr;
    return from ? from->name : QString();
}

// An audio track that listens to this one, ready to be recorded: what is played by hand meanwhile is in it
void recordLive(int trackId) {
    auto& a = App::get();
    auto& e = a.engine();
    if (e.isRecording() || e.countingIn()) return;
    int id;
    QString name;
    {
        auto g = a.project().lock();
        Project& p = a.project();
        const Track* from = p.track(trackId);
        if (!from) return;
        name = trackId == MASTER_ID ? QStringLiteral("the song") : from->name;
        Track n;
        n.id = p.newId();
        n.kind = TrackKind::Audio;
        n.name = p.uniqueTrackName(trackId == MASTER_ID ? QStringLiteral("Song live") : from->name + QStringLiteral(" live"));
        n.color = from->color;
        n.volume = roughmix::volumeOf(0);       // sounds as what it was made from
        n.source = trackId == MASTER_ID ? int(Track::THE_SONG) : trackId;
        int at = int(p.tracks.size());
        if (trackId != MASTER_ID) {
            if (from->output != NO_OUTPUT) n.output = from->output;        // in the same group
            at = p.trackIndex(trackId) + 1;
            for (const auto& own : { groups::members(p, trackId), outputs::of(p, trackId) })
                for (const int t : own) at = std::max(at, p.trackIndex(t) + 1);
        }
        id = p.insertTrack(at, n);
        ++p.structureVersion;
    }
    a.notifyChanged(true);
    a.selectTrack(id);
    a.commit(QStringLiteral("Record live"));
    if (e.recordArmed()) e.recordOn(id, true);
    else e.setRecordArmed(true, id);
    emit e.transportChanged();
    emit a.statusMessage(QStringLiteral("Press Play: %1 is recorded as you hear it, with every knob you turn. Stop when you are done.").arg(name));
}

static void addOutputs(int trackId, const std::vector<std::pair<int, QString>>& wanted, const QString& said) {
    auto& a = App::get();
    int made = 0;
    {
        auto g = a.project().lock();
        Project& p = a.project();
        for (const auto& [output, name] : wanted) {
            if (outputs::find(p, trackId, output)) continue;
            const int id = outputs::add(p, trackId, output, name);
            if (!id) continue;
            ++made;
            const Track* kit = p.track(trackId);
            if (!pads::is(*kit)) continue;
            // A pad that already plays goes on as loud, on the same side, and in the same reverb
            Track& bus = *p.track(id);
            bus.volume = kit->volume;
            bus.pan = kit->pan;
            for (const Send& s : kit->sends) if (!p.leadsTo(s.target, id)) bus.sends.push_back(s);
        }
    }
    if (!made) return;
    a.notifyChanged(true);
    a.commit(made == 1 ? QStringLiteral("Track for an output") : QStringLiteral("Tracks for the outputs"));
    emit a.statusMessage(said);
}

void showOutputMenu(int trackId, const std::vector<std::pair<int, QString>>& all, const QString& said) {
    auto& a = App::get();
    std::vector<std::pair<int, QString>> missing;
    QMenu menu;
    for (const auto& o : all) {
        int bus;
        { auto g = a.project().lock(); bus = outputs::find(a.project(), trackId, o.first); }
        if (!bus) missing.push_back(o);
        QAction* one = menu.addAction(menuText(o.second));
        one->setCheckable(true);
        one->setChecked(bus != 0);
        QObject::connect(one, &QAction::triggered, [trackId, bus, o, said] {
            if (!bus) { addOutputs(trackId, { o }, said); return; }
            auto& a = App::get();
            { auto g = a.project().lock(); a.project().removeTrack(bus); }
            a.notifyChanged(true);
            a.commit(QStringLiteral("Remove the track of %1").arg(o.second));
        });
    }
    if (missing.size() > 1) {
        menu.addSeparator();
        menu.addAction(QStringLiteral("All of them"), [trackId, missing, said] { addOutputs(trackId, missing, said); });
    }
    menu.exec(QCursor::pos());
}

// What can be done on several tracks at once
static void showTracksMenu(const std::vector<int>& ids, const QPoint& globalPos) {
    auto& a = App::get();
    QMenu m;
    const auto edit = [ids](const QString& label, const std::function<void(Project&, int)>& fn) {
        editGroups(label, [&](Project& p) { for (const int id : ids) if (p.track(id)) fn(p, id); });
    };
    m.addAction(QStringLiteral("%1 tracks").arg(ids.size()))->setEnabled(false);
    m.addAction(QStringLiteral("Color…"), [edit] {
        const QColor c = QColorDialog::getColor(Qt::white, nullptr, QStringLiteral("Track color"));
        if (c.isValid()) edit(QStringLiteral("Track color"), [c](Project& p, int id) { p.track(id)->color = c; });
    });
    bool frozen = false, grouped = false, thawed = false;
    {
        auto g = a.project().lock();
        const Project& p = a.project();
        QMenu* sub = m.addMenu(QStringLiteral("Group"));
        sub->addAction(QStringLiteral("New group with these tracks\tCtrl+G"), [id = ids.front()] { groupTrack(id); });
        QMenu* out = m.addMenu(QStringLiteral("Goes to"));
        const auto go = [&](const QString& name, int to) { out->addAction(menuText(name), [edit, to] { edit(QStringLiteral("Output"), [to](Project& p, int id) { if (id != to && !p.leadsTo(to, id)) p.track(id)->output = to; }); }); };
        go(QStringLiteral("Master"), MASTER_ID);
        bool first = true;
        for (const Track& t : p.tracks) {
            const bool own = std::find(ids.begin(), ids.end(), t.id) != ids.end();
            if (own) {
                frozen |= !t.frozen.isEmpty();
                thawed |= t.frozen.isEmpty() && t.kind != TrackKind::Bus && t.machine.isEmpty();
                grouped |= groups::groupOf(p, t.id) != 0;
            } else if (t.group) {
                if (first) sub->addSeparator();
                first = false;
                sub->addAction(menuText(t.name), [edit, to = t.id] { edit(QStringLiteral("Move to a group"), [to](Project& p, int id) { groups::join(p, id, to); }); });
            } else if (t.kind == TrackKind::Bus && !t.outputOf) go(t.name, t.id);
        }
        if (grouped) {
            sub->addSeparator();
            sub->addAction(QStringLiteral("Leave the group"), [edit] { edit(QStringLiteral("Leave the group"), [](Project& p, int id) { groups::leave(p, id); }); });
        }
    }
    m.addSeparator();
    if (thawed) m.addAction(QStringLiteral("Freeze (uses no processor)"), [ids] {
        for (const int id : ids) {
            bool can;
            { auto g = App::get().project().lock(); const Track* t = App::get().project().track(id); can = t && t->frozen.isEmpty() && t->kind != TrackKind::Bus && t->machine.isEmpty(); }
            if (can) freezeTrack(id);
        }
    });
    if (frozen) m.addAction(QStringLiteral("Unfreeze"), [ids] {
        for (const int id : ids) {
            bool can;
            { auto g = App::get().project().lock(); const Track* t = App::get().project().track(id); can = t && !t->frozen.isEmpty(); }
            if (can) freeze::thaw(id);
        }
    });
    m.addAction(QStringLiteral("Duplicate tracks"), [ids] { duplicateTracks(ids); });
    m.addSeparator();
    m.addAction(QStringLiteral("Delete %1 tracks").arg(ids.size()), [ids] { deleteTracks(ids); });
    m.exec(globalPos);
}

void showTrackMenu(int trackId, const QPoint& globalPos) {
    auto& a = App::get();
    if (const auto ids = a.tracksWith(trackId); ids.size() > 1) { showTracksMenu(ids, globalPos); return; }
    QString name;
    bool sampled = false, outside = false;
    bool instrument = false, master = trackId == MASTER_ID, frozen = false, bus = false, audio = false, plugin = false;
    int input = 0, source = 0;
    {
        auto g = a.project().lock();
        const Track* t = a.project().track(trackId);
        if (!t) return;
        name = t->name;
        instrument = t->isInstrument();
        frozen = !t->frozen.isEmpty();
        bus = t->kind == TrackKind::Bus;
        sampled = own::canBeSampled(*t);
        plugin = instrument && t->type == InstrumentType::Vst3;
        audio = t->kind == TrackKind::Audio;
        input = t->input;
        source = t->source;
        outside = !t->machine.isEmpty();
    }
    QMenu m;
    if (instrument) m.addAction(QStringLiteral("Open instrument"), [trackId] { App::get().openInstrument(trackId); });
    if (!master) {
        m.addAction(QStringLiteral("Rename…\tF2"), [trackId] { renameTrack(trackId); });
        m.addAction(QStringLiteral("Color…"), [trackId] {
            const QColor c = QColorDialog::getColor(Qt::white, nullptr, QStringLiteral("Track color"));
            if (c.isValid()) editTrack(trackId, QStringLiteral("Track color"), [c](Track& t) { t.color = c; });
        });
    }

    if (audio) addInputActions(m, trackId, input, source);
    if (!master) addGroupActions(m, trackId);
    if (instrument) fillLayerMenu(*m.addMenu(QStringLiteral("Layers")), trackId);
    if (instrument && Extensions::get().machines) fillMachineMenu(*m.addMenu(QStringLiteral("Played by")), trackId);

    // Generators and note tools from plugins (Compose Tools), applied to the clip on the loop section
    const auto& ext = Extensions::get();
    if (instrument && (!ext.generators.isEmpty() || !ext.noteTools.isEmpty())) {
        m.addSeparator();
        static unsigned seed = 7;
        auto applyToSection = [trackId](const QString& label, const std::function<void(Pattern&, int lengthSteps)>& fn) {
            auto& a = App::get();
            const int clipId = a.clipForSection(trackId, true);
            {
                auto g = a.project().lock();
                Clip* c = a.project().clip(clipId);
                Pattern* p = c ? a.project().pattern(c->patternId) : nullptr;
                if (!p) return;
                fn(*p, std::max(1, p->length / TICKS_PER_STEP));
            }
            emit a.notesChanged(0);
            a.commit(label);
        };
        if (!ext.generators.isEmpty()) {
            auto* gen = m.addMenu(QStringLiteral("Generate"));
            QMap<QString, QMenu*> subs;
            for (const auto& g : ext.generators) {
                const QStringList parts = g.menuPath.split(QLatin1Char('/'));
                QMenu* target = gen;
                if (parts.size() > 1) {
                    if (!subs.contains(parts.first())) subs[parts.first()] = gen->addMenu(parts.first());
                    target = subs[parts.first()];
                }
                auto generate = g.generate;
                target->addAction(parts.last(), [applyToSection, generate, trackId] {
                    applyToSection(QStringLiteral("Generate"), [generate, trackId](Pattern& p, int count) {
                        const int bar = barTicks();
                        const Track* t = App::get().project().track(trackId);
                        const auto notes = noteedits::fromFour(generate(noteedits::lengthInFour(count * TICKS_PER_STEP, bar) / TICKS_PER_STEP, ++seed), bar);
                        steps::write(p, notes, defaultKey(trackId), t && pads::is(*t));
                    });
                });
            }
        }
        for (const auto& tool : ext.noteTools) {
            if (!tool.inSequencer) continue;
            auto apply = tool.apply;
            const QString label = tool.label;
            m.addAction(tool.menuPath, [applyToSection, apply, label] {
                applyToSection(label, [apply](Pattern& p, int) { NoteToolContext ctx; ctx.seed = ++seed; apply(p.notes, ctx); });
            });
        }
        m.addAction(QStringLiteral("Clear notes on the loop section"), [trackId] {
            auto& a = App::get();
            const int clipId = a.clipForSection(trackId, false);
            if (!clipId) return;
            {
                auto g = a.project().lock();
                if (Clip* c = a.project().clip(clipId)) if (Pattern* p = a.project().pattern(c->patternId)) p->notes.clear();
            }
            emit a.notesChanged(0);
            a.commit(QStringLiteral("Clear notes"));
        });
    }

    if (!master) {
        m.addSeparator();
        if (frozen) m.addAction(QStringLiteral("Unfreeze"), [trackId] { freeze::thaw(trackId); });
        else if (!bus && !outside) m.addAction(QStringLiteral("Freeze (uses no processor)"), [trackId] { freezeTrack(trackId); });
        if (!outside) m.addAction(QStringLiteral("Bounce to an audio track"), [trackId] { bounceTrack(trackId); });   // a machine has to be recorded
        if (!outside) m.addAction(QStringLiteral("Record what it plays, live"), [trackId] { recordLive(trackId); });
        if (plugin) m.addAction(QStringLiteral("Write the notes the plugin plays"), [trackId] { writePluginNotes(trackId); });
        if (sampled) {
            auto* own = m.addMenu(QStringLiteral("Sample this instrument"));
            own->addAction(QStringLiteral("Light: a note out of four"), [trackId] { sampleInstrument(trackId, false); });
            own->addAction(QStringLiteral("Detailed: a note out of three, three strengths"), [trackId] { sampleInstrument(trackId, true); });
        }
        m.addAction(QStringLiteral("Duplicate track"), [trackId] { duplicateTrack(trackId); });
        m.addAction(QStringLiteral("Save track for other songs…"), [trackId] { saveTrack(trackId); });
        int above = -1, below = -1; // track to put this one before (0 = at the end, -1 = no room)
        {
            auto g = a.project().lock();
            const auto& ts = a.project().tracks;
            // Among those that are shown, over the tracks of a group
            std::vector<int> shown;
            const auto inside = groups::members(a.project(), trackId);
            for (const auto& t : ts) if (!groups::hidden(a.project(), t.id) && std::find(inside.begin(), inside.end(), t.id) == inside.end()) shown.push_back(t.id);
            const size_t i = size_t(std::find(shown.begin(), shown.end(), trackId) - shown.begin());
            if (i > 0 && i < shown.size()) above = shown[i - 1];
            if (i + 1 < shown.size()) below = i + 2 < shown.size() ? shown[i + 2] : 0;
        }
        m.addAction(QStringLiteral("Move up"), [trackId, above] { moveTrack(trackId, above); })->setEnabled(above >= 0);
        m.addAction(QStringLiteral("Move down"), [trackId, below] { moveTrack(trackId, below); })->setEnabled(below >= 0);
        m.addSeparator();
        m.addAction(QStringLiteral("Delete track"), [trackId] { deleteTracks({ trackId }); });
    } else m.addAction(QStringLiteral("Record the song, live"), [] { recordLive(MASTER_ID); });
    m.exec(globalPos);
}

} // namespace halfstar

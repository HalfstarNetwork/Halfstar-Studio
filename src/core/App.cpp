#include "App.h"
#include "Groups.h"
#include "core/SaveFile.h"
#include "ProjectDoc.h"
#include "Section.h"
#include "Extensions.h"
#include "Freeze.h"
#include "Mixes.h"
#include "ProjectFiles.h"
#include "ProjectStore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <algorithm>
#include <optional>

namespace halfstar {

static App* s_app = nullptr;

App& App::get() { return *s_app; }
void App::create() {
    if (s_app) return;
    s_app = new App();
    // Plugin modules register their tools, formats and templates, then the
    // first project is built from the default template.
    modules::startupAll();
    files::loadUserTemplates();
    s_app->newProject();
}

void App::destroy() {
    modules::shutdownAll();
    delete s_app;
    s_app = nullptr;
}

App::App() {
    m_engine = std::make_unique<AudioEngine>(m_project);
    connect(m_engine.get(), &AudioEngine::recordingFinished, this, [this](int clip) {
        notifyChanged(true);
        selectClip(clip);
        commit(QStringLiteral("Record"));
    });
    connect(m_engine.get(), &AudioEngine::pluginEdited, this, [this](const QString& param, bool known, bool done) {
        if (!done) return;
        QString name;
        if (known) { auto g = m_project.lock(); name = resolveParam(m_project, param).info.name; }
        if (known) commit(QStringLiteral("Adjust %1").arg(name));
        markModified();
    });
    m_writer.setMaxThreadCount(1);
    auto* t = new QTimer(this);
    connect(t, &QTimer::timeout, this, &App::autosaveTick);
    t->start(30 * 1000);
}

QString App::userDir() {
    QString d = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
    if (d.isEmpty()) d = QDir::homePath();
    d += "/Halfstar Studio";
    QDir().mkpath(d);
    return d;
}
QString App::projectsDir() {
    QString d = QSettings().value("folders/projects").toString();
    if (d.isEmpty()) d = userDir() + "/Projects";
    QDir().mkpath(d);
    return d;
}

void App::selectTrack(int id) {
    selectTracks(m_selectedTracks.count(id) ? m_selectedTracks : std::set<int> { id }, id);
}

std::set<int> App::selectedTracks() const { return m_selectedTracks.empty() ? std::set<int> { m_selectedTrack } : m_selectedTracks; }

void App::selectTracks(const std::set<int>& wanted, int current) {
    std::set<int> ids = wanted;
    if (ids.empty()) return;
    if (!ids.count(current)) current = *ids.begin();
    if (ids.size() == 1 || current == MASTER_ID) ids.clear();
    ids.erase(MASTER_ID);
    if (m_selectedTrack == current && m_selectedTracks == ids) return;
    m_selectedTrack = current;
    m_selectedTracks = std::move(ids);
    emit trackSelected(current);
}

void App::pickTrack(int id, bool add, bool range) {
    if ((!add && !range) || id == MASTER_ID || m_selectedTrack == MASTER_ID) { selectTracks({ id }, id); return; }
    std::set<int> ids = selectedTracks();
    if (range) {
        auto g = m_project.lock();
        const int here = m_project.trackIndex(m_selectedTrack), there = m_project.trackIndex(id), from = std::min(here, there), to = std::max(here, there);
        if (!add) ids.clear();
        for (int i = std::max(0, from); i <= to; ++i) if (const int t = m_project.tracks[size_t(i)].id; !groups::hidden(m_project, t)) ids.insert(t);
        // It goes on from the same one the next time
        const int first = m_selectedTrack;
        g.unlock();
        selectTracks(ids, first);
        return;
    }
    if (ids.count(id) && ids.size() > 1) {
        ids.erase(id);
        selectTracks(ids, id == m_selectedTrack ? *ids.begin() : m_selectedTrack);
    } else {
        ids.insert(id);
        selectTracks(ids, id);
    }
}

std::vector<int> App::tracksWith(int id) {
    if (!m_selectedTracks.count(id)) return { id };
    auto g = m_project.lock();
    std::vector<int> out;
    for (const Track& t : m_project.tracks) if (m_selectedTracks.count(t.id)) out.push_back(t.id);
    return out;
}

void App::selectClip(int id) {
    selectClips(id ? std::set<int> { id } : std::set<int> {}, id);
}

void App::selectClips(const std::set<int>& ids, int current) {
    if (!ids.count(current)) current = ids.empty() ? 0 : *ids.begin();
    if (m_selectedClip == current && m_selectedClips == ids) return;
    m_selectedClip = current;
    m_selectedClips = ids;
    emit clipSelected(current);
}

void App::fixSelection(const Clip* was) {
    auto g = m_project.lock();
    if (!m_project.track(m_selectedTrack))
        m_selectedTrack = m_project.tracks.empty() ? MASTER_ID : m_project.tracks.front().id;
    std::erase_if(m_selectedTracks, [this](int id) { return !m_project.track(id); });
    if (m_selectedTracks.size() < 2 || !m_selectedTracks.count(m_selectedTrack)) m_selectedTracks.clear();
    std::erase_if(m_selectedClips, [this](int id) { return !m_project.clip(id); });
    if (m_selectedClip && !m_project.clip(m_selectedClip)) m_selectedClip = m_selectedClips.empty() ? 0 : *m_selectedClips.begin();
    // A part of a clip that is whole again, or the other way round: what is there now
    if (!m_selectedClip && was)
        for (const Clip& c : m_project.clips) {
            const int middle = was->start + was->length / 2;
            if (c.track != was->track || c.type != was->type || c.audioPath != was->audioPath || c.patternId != was->patternId || c.paramId != was->paramId) continue;
            if (middle < c.start || middle >= c.start + c.length) continue;
            m_selectedClip = c.id;
            m_selectedClips = { c.id };
            break;
        }
}

int App::clipForSection(int trackId, bool create) {
    int start;
    { auto g = m_project.lock(); start = m_project.loopStart; }
    return clipAtTick(trackId, start, create);
}

int App::clipAtTick(int trackId, int tick, bool create) {
    int id = 0;
    bool created = false;
    { auto g = m_project.lock(); id = section::clipAt(m_project, trackId, tick, create, &created); }
    if (created) notifyChanged(false);
    return id;
}

void App::openPianoRoll(int clipId, int tick) {
    int track;
    {
        auto g = m_project.lock();
        const Clip* c = m_project.clip(clipId);
        if (!c || c->type != ClipType::Notes) return;
        track = c->track;
        section::focus(m_project, *c, tick);
    }
    selectTrack(track);
    selectClip(clipId);
    notifyChanged(false);
    emit pianoRollRequested();
}

void App::notifyChanged(bool structural) {
    if (structural) {
        for (auto& p : m_engine->leavingPlugins()) m_unloaded.insert(p.id, { p.path, p.state });
        m_engine->syncRuntime();
    }
    emit projectChanged();
}

void App::markModified() {
    if (m_modified) return;
    m_modified = true;
    emit titleChanged();
}

int App::createAutomation(const QString& paramId) {
    int clipId = 0;
    QString label;
    {
        auto g = m_project.lock();
        ParamRef r = resolveParam(m_project, paramId);
        if (!r.valid()) return 0;
        label = r.label;
        const QStringList parts = paramId.split(QLatin1Char('/'));
        const int trackId = parts.size() > 1 ? parts[1].toInt() : MASTER_ID;
        Track* t = m_project.track(trackId);
        if (!t) return 0;
        if (!t->automation.contains(paramId)) t->automation << paramId;
        Clip c;
        c.id = clipId = m_project.newId();
        c.type = ClipType::Automation;
        c.track = trackId;
        c.start = m_project.loopStart;
        c.length = std::max(m_project.meter.barTicks(), m_project.loopEnd - m_project.loopStart);
        c.paramId = paramId;
        c.points = { { 0, r.norm() }, { c.length, r.norm() } };
        m_project.clips.push_back(c);
    }
    notifyChanged(false);
    commit(QStringLiteral("Create automation"));
    emit statusMessage(QStringLiteral("Automation lane created for \"%1\" in the Arrangement.").arg(label));
    return clipId;
}

void App::thawChanged() {
    const QStringList names = freeze::thawChanged(m_project);
    if (names.isEmpty()) return;
    notifyChanged(true);
    emit statusMessage(QStringLiteral("%1 changed: no longer frozen.").arg(names.join(QStringLiteral(", "))));
}

void App::commit(const QString& label, bool together) {
    thawChanged();
    const Snapshot snap = m_snapshots.take(m_project);
    if (m_undoIndex >= 0 && m_base == snap) return;
    m_history.resize(size_t(m_undoIndex + 1));
    // The notches of a wheel are one step
    const bool same = together && m_together.isValid() && m_together.elapsed() < 700 && !m_history.empty() && m_history.back().label == label;
    if (together) m_together.start();
    else m_together.invalidate();
    if (same) m_history.back().after = snap;
    else m_history.push_back({ label, m_base, snap });
    if (m_history.size() > 200) m_history.erase(m_history.begin());
    m_undoIndex = int(m_history.size()) - 1;
    m_base = snap;
    if (!m_modified) { m_modified = true; emit titleChanged(); }
    emit historyChanged();
}

// What is done in the window of a plugin is not in the history: one that comes back with an undo is
// as it was when it left. The project is locked
void App::bringPluginsBack() {
    const auto restore = [this](int id, const QString& path, QByteArray& state) {
        if (const auto it = m_unloaded.constFind(id); it != m_unloaded.constEnd() && it->first == path) state = it->second;
    };
    const auto effects = [&](Track& t) { for (EffectSlot& e : t.effects) if (e.type == EffectType::Vst3 && !m_engine->effectPlugin(e.uid)) restore(e.uid, e.pluginPath, e.pluginState); };
    for (Track& t : m_project.tracks) {
        if (t.isInstrument() && t.type == InstrumentType::Vst3 && !m_engine->trackPlugin(t.id)) restore(t.id, t.pluginPath, t.pluginState);
        effects(t);
    }
    effects(m_project.master);
}

// One step in the history, back or forth
void App::step(const Snapshot& from, const Snapshot& to) {
    m_together.invalidate();
    // The plugins follow when the song goes from one of its mixes to another
    std::vector<Mix> kept;
    int mix = 0;
    std::optional<Clip> selected;
    {
        auto g = m_project.lock();
        kept = m_project.mixes;
        mix = m_project.mix;
        if (const Clip* c = m_project.clip(m_selectedClip)) selected = *c;
    }
    // Read apart, then put in place at once: the sound does not wait for it
    if (m_shared) {
        // Others worked in the meantime: only our own changes are taken back
        const QJsonObject now = m_project.toJson();
        doc::Doc d = doc::flatten(now);
        doc::apply(d, doc::diff(doc::flatten(from.json()), doc::flatten(to.json())));
        Project next;
        if (next.fromJson(doc::build(d, now))) m_project.adopt(next);
    } else {
        m_snapshots.restore(m_project, to);
    }
    { auto g = m_project.lock(); bringPluginsBack(); }
    if (m_project.mix != mix)
        for (const Mix& m : kept) if (m.id == m_project.mix) m_engine->restoreEffectStates(mixes::pluginStates(m));
    m_base = m_snapshots.take(m_project);
    fixSelection(selected ? &*selected : nullptr);
    m_modified = true;
    notifyChanged(true);
    emit notesChanged(0);
    emit historyChanged();
    emit titleChanged();
}

void App::undo() {
    emit finishEdits();
    if (!canUndo()) return;
    const Edit e = m_history[size_t(m_undoIndex--)];
    step(e.after, e.before);
}

void App::redo() {
    emit finishEdits();
    if (!canRedo()) return;
    const Edit e = m_history[size_t(++m_undoIndex)];
    step(e.before, e.after);
}

QStringList App::history() const {
    QStringList l;
    for (const Edit& e : m_history) l << e.label;
    return l;
}

void App::goTo(int index) {
    emit finishEdits();
    index = std::clamp(index, 0, int(m_history.size()) - 1);
    if (index == m_undoIndex || m_history.empty()) return;
    if (m_shared) {     // only our own changes: one after the other, around those of the others
        while (m_undoIndex > index) undo();
        while (m_undoIndex < index) redo();
        return;
    }
    m_undoIndex = index;
    step({}, m_history[size_t(index)].after);
}

void App::loadShared(const QJsonObject& project) {
    Project next;
    if (!next.fromJson(project)) return;
    m_project.adopt(next);
    m_shared = true;
    m_base = m_snapshots.take(m_project);
    const int track = m_selectedTrack, clip = m_selectedClip;
    fixSelection();
    m_modified = true;
    notifyChanged(true);
    thawChanged();
    if (track != m_selectedTrack) emit trackSelected(m_selectedTrack);
    if (clip != m_selectedClip) emit clipSelected(m_selectedClip);
    emit titleChanged();
}

void App::resetHistory() {
    m_history.clear();
    m_unloaded.clear();
    m_undoIndex = -1;
    m_shared = false;
    m_base = {};
    commit(QStringLiteral("Open"));
    m_modified = false;
    emit titleChanged();
}

void App::newProject(const QString& templateId) {
    m_engine->stop();
    {
        auto g = m_project.lock();
        buildFromTemplate(m_project, templateId.isEmpty() ? defaultTemplateId() : templateId);
        m_project.title = QStringLiteral("Untitled");
    }
    startAgain();
}

void App::takeProject(const Project& p) {
    m_engine->stop();
    const QJsonObject json = p.toJson();
    { auto g = m_project.lock(); m_project.fromJson(json); }
    startAgain();
    markModified();
}

// The project was replaced by one that has no file yet
void App::startAgain() {
    m_path.clear();
    m_engine->setRecordingsDir(QString());
    m_selectedTrack = -1;
    m_selectedTracks.clear();
    m_selectedClip = 0;
    m_selectedClips.clear();
    fixSelection();
    m_engine->setPosition(m_project.loopStart);
    notifyChanged(true);
    emit trackSelected(m_selectedTrack);
    emit clipSelected(m_selectedClip);
    resetHistory();
    emit projectReplaced();
}

bool App::openProject(const QString& path, QString* err, const QString& source) {
    m_engine->stop();
    waitForAutosave();
    Project tmp;
    const QString from = source.isEmpty() ? path : source;
    if (!tmp.load(from, err)) return false;
    // Autosaves are written relative to the real project folder
    if (from != path) { QFile f(from); f.open(QIODevice::ReadOnly); tmp.fromJson(QJsonDocument::fromJson(f.readAll()).object(), QFileInfo(path).absolutePath()); }
    // Sounds that moved with the project, or whose pack is somewhere else since an update
    if (!files::missing(tmp).isEmpty()) files::relink(tmp, files::usualPlaces(path));
    freeze::thawLost(tmp);
    m_project.adopt(tmp);
    m_path = path;
    attachProjectFolder();
    ProjectStore::addRecent(path);
    m_selectedTrack = -1;
    m_selectedTracks.clear();
    m_selectedClip = 0;
    m_selectedClips.clear();
    fixSelection();
    m_engine->setPosition(m_project.loopStart);
    notifyChanged(true);
    emit trackSelected(m_selectedTrack);
    emit clipSelected(m_selectedClip);
    resetHistory();
    emit projectReplaced();
    if (from != path) { m_modified = true; emit titleChanged(); }
    return true;
}

bool App::saveProject(const QString& path, QString* err) {
    emit finishEdits();
    waitForAutosave();
    m_engine->storePluginStates();
    const QString folder = QFileInfo(path).absolutePath();
    // Files are copied and written without the lock: the song goes on playing meanwhile.
    // Every project folder is self-contained: copy external samples inside
    ProjectStore::collectSamples(m_project, folder);
    ProjectStore::snapshotVersion(path);
    {
        auto g = m_project.lock();
        if (m_project.title.isEmpty() || m_project.title == QStringLiteral("New project") || m_project.title == QStringLiteral("Untitled"))
            m_project.title = QFileInfo(path).completeBaseName();
    }
    const bool saved = m_project.save(path, err);
    m_engine->syncRuntime();        // the sounds have another place, saved or not
    if (!saved) return false;
    QFile::remove(ProjectStore::autosavePath(path));
    if (m_path.isEmpty()) QFile::remove(ProjectStore::untitledAutosavePath());
    m_path = path;
    attachProjectFolder();
    ProjectStore::addRecent(path);
    m_modified = false;
    emit titleChanged();
    return true;
}

void App::projectMoved(const QString& from, const QString& to) {
    if (m_path.isEmpty() || from == to || QDir::cleanPath(m_path) != QDir::cleanPath(from)) return;
    const QString before = QDir::cleanPath(QFileInfo(from).absolutePath()) + QLatin1Char('/');
    const QString after = QDir::cleanPath(QFileInfo(to).absolutePath()) + QLatin1Char('/');
    {
        auto g = m_project.lock();
        for (const QString& f : m_project.referencedFiles())
            if (const QString clean = QDir::cleanPath(f); clean.startsWith(before)) m_project.replaceFile(f, after + clean.mid(before.size()));
        m_project.title = QFileInfo(to).completeBaseName();
    }
    // The history too: undo must not look for the sounds where they were
    const auto moved = [&](QByteArray& json) { json.replace('"' + before.toUtf8(), '"' + after.toUtf8()); };
    for (Edit& e : m_history) { moved(e.before.song); moved(e.after.song); }
    m_path = to;
    attachProjectFolder();
    m_base = m_snapshots.take(m_project);
    notifyChanged(true);
    emit titleChanged();
}

bool App::saveAsNew(const QString& name, QString* err) {
    const QString folder = QDir(projectsDir()).filePath(ProjectStore::uniqueFolderName(name));
    if (!QDir().mkpath(folder + QStringLiteral("/Audio"))) {
        if (err) *err = QStringLiteral("Could not create the project folder.");
        return false;
    }
    { auto g = m_project.lock(); m_project.title = QFileInfo(folder).fileName(); }
    return saveProject(QDir(folder).filePath(QFileInfo(folder).fileName() + QStringLiteral(".hstudio")), err);
}

void App::attachProjectFolder() {
    if (m_path.isEmpty()) { m_engine->setRecordingsDir(QString()); return; }
    m_engine->setRecordingsDir(QDir(QFileInfo(m_path).absolutePath()).filePath(QStringLiteral("Audio")));
}

void App::autosaveTick() {
    const int minutes = QSettings().value("project/autosaveMinutes", 2).toInt();
    if (minutes <= 0 || !m_modified) return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - m_lastAutosave < qint64(minutes) * 60 * 1000) return;
    autosave();
}

void App::autosave() {
    if (m_writer.activeThreadCount()) return;           // a slow disk: the next time
    m_lastAutosave = QDateTime::currentMSecsSinceEpoch();
    const QString target = m_path.isEmpty() ? ProjectStore::untitledAutosavePath() : ProjectStore::autosavePath(m_path);
    m_engine->storePluginStates();
    // Save relative to the real project folder so collected samples resolve
    const QString base = m_path.isEmpty() ? QString() : QFileInfo(m_path).absolutePath();
    auto copy = std::make_shared<Project>();
    m_project.copyTo(*copy);
    m_writer.start([this, copy = std::move(copy), target, base] {
        QString error;
        const bool ok = saveFile(target, QJsonDocument(copy->toJson(base)).toJson(QJsonDocument::Compact), &error);
        const QString said = ok ? QStringLiteral("Autosaved") : QStringLiteral("The project could not be autosaved: %1").arg(error);
        QMetaObject::invokeMethod(this, [this, said] { emit statusMessage(said); }, Qt::QueuedConnection);
    });
}

} // namespace halfstar

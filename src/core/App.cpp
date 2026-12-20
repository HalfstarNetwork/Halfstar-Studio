#include "App.h"
#include "Extensions.h"
#include "ProjectStore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>

namespace halfstar {

static App* s_app = nullptr;

App& App::get() { return *s_app; }
void App::create() {
    if (s_app) return;
    s_app = new App();
    // Plugin modules register their tools, formats and templates, then the
    // first project is built from the default template.
    modules::startupAll();
    s_app->newProject();
}

void App::destroy() {
    modules::shutdownAll();
    delete s_app;
    s_app = nullptr;
}

App::App() {
    m_engine = std::make_unique<AudioEngine>(m_project);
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

void App::setCurrentPattern(int id) {
    if (m_currentPattern == id) return;
    m_currentPattern = id;
    g_currentPatternId = id;
    emit patternChanged(id);
}

void App::selectChannel(int id) {
    if (m_selectedChannel == id) return;
    m_selectedChannel = id;
    emit channelSelected(id);
}

void App::selectTrack(int t) {
    if (m_selectedTrack == t) return;
    m_selectedTrack = t;
    emit trackSelected(t);
}

void App::notifyChanged(bool structural) {
    if (structural) m_engine->syncRuntime();
    emit projectChanged();
}

int App::createAutomation(const QString& paramId) {
    int clipId = 0;
    QString label;
    {
        auto g = m_project.lock();
        ParamRef r = resolveParam(m_project, paramId);
        if (!r.valid()) return 0;
        label = r.label;
        const int bar = int(m_engine->positionTicks()) / TICKS_PER_BAR * TICKS_PER_BAR;
        const int start = m_project.songMode ? bar : 0;
        const int len = 4 * TICKS_PER_BAR;
        // First lane that is free over that time range
        int lane = -1;
        for (int l = 0; l < int(m_project.lanes.size()) && lane < 0; ++l) {
            bool busy = false;
            for (auto& c : m_project.clips)
                if (c.lane == l && c.start < start + len && c.start + c.length > start) { busy = true; break; }
            if (!busy) lane = l;
        }
        if (lane < 0) {
            Lane l;
            l.name = QStringLiteral("Track %1").arg(m_project.lanes.size() + 1);
            l.color = Project::paletteColor(int(m_project.lanes.size()));
            m_project.lanes.push_back(l);
            lane = int(m_project.lanes.size()) - 1;
        }
        if (m_project.lanes[size_t(lane)].name.startsWith(QStringLiteral("Track ")))
            m_project.lanes[size_t(lane)].name = QStringLiteral("Auto · ") + r.info.name;
        Clip c;
        c.id = clipId = m_project.newId();
        c.type = ClipType::Automation;
        c.lane = lane;
        c.start = start;
        c.length = len;
        c.paramId = paramId;
        c.paramName = r.label;
        c.points = { { 0, r.norm() }, { len, r.norm() } };
        m_project.clips.push_back(c);
    }
    notifyChanged(false);
    commit(QStringLiteral("Create automation"));
    emit statusMessage(QStringLiteral("Automation created for \"%1\" in the Arrangement (switch to Song mode to hear it).").arg(label));
    return clipId;
}

void App::commit(const QString& label) {
    QByteArray snap;
    {
        auto g = m_project.lock();
        snap = QJsonDocument(m_project.toJson()).toJson(QJsonDocument::Compact);
    }
    if (m_undoIndex >= 0 && m_history[size_t(m_undoIndex)].second == snap) return;
    m_history.resize(size_t(m_undoIndex + 1));
    m_history.push_back({ label, snap });
    if (m_history.size() > 200) m_history.erase(m_history.begin());
    m_undoIndex = int(m_history.size()) - 1;
    if (!m_modified) { m_modified = true; emit titleChanged(); }
    emit historyChanged();
}

void App::restore(const QByteArray& snapshot) {
    {
        auto g = m_project.lock();
        m_project.fromJson(QJsonDocument::fromJson(snapshot).object());
    }
    if (!m_project.pattern(m_currentPattern) && !m_project.patterns.empty()) setCurrentPattern(m_project.patterns.front().id);
    if (!m_project.channel(m_selectedChannel)) m_selectedChannel = m_project.channels.empty() ? 0 : m_project.channels.front().id;
    m_modified = true;
    notifyChanged(true);
    emit historyChanged();
    emit titleChanged();
}

void App::undo() {
    if (!canUndo()) return;
    --m_undoIndex;
    restore(m_history[size_t(m_undoIndex)].second);
}

void App::redo() {
    if (!canRedo()) return;
    ++m_undoIndex;
    restore(m_history[size_t(m_undoIndex)].second);
}

void App::resetHistory() {
    m_history.clear();
    m_undoIndex = -1;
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
    m_path.clear();
    m_engine->setRecordingsDir(QString());
    m_currentPattern = -1;
    setCurrentPattern(m_project.patterns.front().id);
    m_selectedChannel = m_project.channels.empty() ? 0 : m_project.channels.front().id;
    notifyChanged(true);
    emit channelSelected(m_selectedChannel);
    resetHistory();
}

bool App::openProject(const QString& path, QString* err, const QString& source) {
    m_engine->stop();
    Project tmp;
    const QString from = source.isEmpty() ? path : source;
    if (!tmp.load(from, err)) return false;
    // Autosaves are written relative to the real project folder
    if (from != path) { QFile f(from); f.open(QIODevice::ReadOnly); tmp.fromJson(QJsonDocument::fromJson(f.readAll()).object(), QFileInfo(path).absolutePath()); }
    {
        auto g = m_project.lock();
        m_project.fromJson(tmp.toJson());
    }
    m_path = path;
    attachProjectFolder();
    ProjectStore::addRecent(path);
    m_currentPattern = -1;
    setCurrentPattern(m_project.patterns.front().id);
    m_selectedChannel = m_project.channels.empty() ? 0 : m_project.channels.front().id;
    notifyChanged(true);
    emit channelSelected(m_selectedChannel);
    resetHistory();
    if (from != path) { m_modified = true; emit titleChanged(); }
    return true;
}

bool App::saveProject(const QString& path, QString* err) {
    m_engine->storePluginStates();
    const QString folder = QFileInfo(path).absolutePath();
    {
        auto g = m_project.lock();
        // Every project folder is self-contained: copy external samples inside
        ProjectStore::collectSamples(m_project, folder);
        ProjectStore::snapshotVersion(path);
        if (m_project.title.isEmpty() || m_project.title == QStringLiteral("New beat") || m_project.title == QStringLiteral("Untitled"))
            m_project.title = QFileInfo(path).completeBaseName();
        if (!m_project.save(path, err)) return false;
    }
    QFile::remove(ProjectStore::autosavePath(path));
    if (m_path.isEmpty()) QFile::remove(ProjectStore::untitledAutosavePath());
    m_path = path;
    attachProjectFolder();
    ProjectStore::addRecent(path);
    m_modified = false;
    m_engine->syncRuntime();
    emit titleChanged();
    return true;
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
    m_lastAutosave = now;
    const QString target = m_path.isEmpty() ? ProjectStore::untitledAutosavePath() : ProjectStore::autosavePath(m_path);
    m_engine->storePluginStates();
    auto g = m_project.lock();
    // Save relative to the real project folder so collected samples resolve
    QFile f(target);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const QString base = m_path.isEmpty() ? QString() : QFileInfo(m_path).absolutePath();
        f.write(QJsonDocument(m_project.toJson(base)).toJson(QJsonDocument::Compact));
        emit statusMessage(QStringLiteral("Autosaved"));
    }
}

} // namespace halfstar

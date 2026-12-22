#include "ShareController.h"
#include "core/App.h"
#include "core/Extensions.h"
#include "core/PluginManager.h"
#include "net/Archive.h"
#include "ui/PluginLook.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace halfstar {

ShareController::ShareController(QObject* parent) : QObject(parent) {}

ShareTarget* ShareController::find(const QString& id) const {
    for (const auto& t : Extensions::get().shareTargets) if (t->id() == id) return t.get();
    return nullptr;
}

QVariantList ShareController::targets() const {
    QVariantList out;
    for (const auto& t : Extensions::get().shareTargets) {
        const auto* plugin = PluginManager::instance().provider(QStringLiteral("share:") + t->id());
        out << QVariantMap { { "id", t->id() }, { "name", t->name() }, { "icon", t->icon() }, { "color", plugin ? PluginLook::of(*plugin).color : PluginLook().color },
                             { "plugin", plugin ? plugin->name : QString() }, { "connected", t->connected() }, { "account", t->account() }, { "hint", t->setupHint() },
                             { "music", t->takesMusic() }, { "projects", t->takesProjects() }, { "privacy", t->hasPrivacy() },
                             { "isPrivate", !plugin || pluginOption(plugin->name, QStringLiteral("private")).toString() != QStringLiteral("false") } };
    }
    return out;
}

void ShareController::reset() {
    if (m_busy) return;
    m_error.clear();
    m_link.clear();
    m_sent = false;
    m_progress = 0;
    emit changed();
}

void ShareController::connectAccount(const QString& id) {
    ShareTarget* t = find(id);
    if (!t || m_connecting) return;
    m_connecting = true;
    m_error.clear();
    emit changed();
    t->connectAccount([this](bool ok, const QString& message) {
        m_connecting = false;
        m_error = ok ? QString() : message;
        emit changed();
    });
}

void ShareController::cancelConnect(const QString& id) {
    if (ShareTarget* t = find(id); t && m_connecting) t->cancelConnect();
}

void ShareController::disconnectAccount(const QString& id) {
    if (ShareTarget* t = find(id)) t->disconnectAccount();
    emit changed();
}

void ShareController::sendFile(const QString& id, const QString& file, const QString& title, const QString& description, const QString& genre, bool isPrivate) {
    ShareJob job;
    job.file = file;
    job.title = title.trimmed();
    job.description = description.trimmed();
    job.genre = genre.trimmed();
    job.isPrivate = isPrivate;
    start(find(id), job);
}

void ShareController::sendProject(const QString& id) {
    auto& a = App::get();
    reset();
    if (a.projectPath().isEmpty() || a.isModified()) { m_error = QStringLiteral("Save the project first."); emit changed(); return; }
    const QFileInfo project(a.projectPath());
    ShareJob job;
    job.project = true;
    job.title = QStringLiteral("%1 (%2)").arg(project.dir().dirName(), QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm")));
    job.file = QDir::temp().filePath(QStringLiteral("halfstar-backup-%1.zip").arg(QDateTime::currentMSecsSinceEpoch()));
    if (!archive::create(project.absolutePath(), project.dir().dirName(), job.file, &m_error)) { emit changed(); return; }
    start(find(id), job, job.file);
}

void ShareController::start(ShareTarget* t, const ShareJob& job, const QString& temporary) {
    if (!t || m_busy) return;
    reset();
    m_current = t;
    m_busy = true;
    emit changed();
    t->upload(job, [this](double p) { m_progress = p; emit progressChanged(); }, [this, temporary](bool ok, const QString& message) {
        if (!temporary.isEmpty()) QFile::remove(temporary);
        m_busy = false;
        m_current = nullptr;
        m_sent = ok;
        // only web pages are offered to be opened
        m_link = ok && message.startsWith(QStringLiteral("https://")) ? message : QString();
        m_error = ok ? QString() : message.isEmpty() ? QStringLiteral("The upload failed.") : message;
        emit changed();
    });
}

void ShareController::cancel() { if (m_current) m_current->cancel(); }

} // namespace halfstar

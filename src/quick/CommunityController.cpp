#include "CommunityController.h"
#include "core/PluginManager.h"
#include "net/Registry.h"

#include <QDesktopServices>
#include <QLocale>
#include <QMessageBox>
#include <QUrl>

namespace halfstar {

CommunityController::CommunityController(QObject* parent) : QObject(parent) {
    connect(&Registry::instance(), &Registry::changed, this, [this] {
        if (!Registry::instance().error().isEmpty()) m_message = Registry::instance().error();
        emit changed();
    });
}

bool CommunityController::loading() const { return Registry::instance().loading(); }

static QString platform() {
#if defined(_WIN32)
    return QStringLiteral("windows");
#elif defined(__APPLE__)
    return QStringLiteral("macos");
#else
    return QStringLiteral("linux");
#endif
}

QVariantList CommunityController::entries(const QString& kind, const QString& query) const {
    const auto& reg = Registry::instance();
    QVariantList out;
    for (const auto& e : reg.entries()) {
        const QString installed = reg.installedVersion(e.id);
        if (kind == QStringLiteral("installed") ? installed.isEmpty() : kind != QStringLiteral("all") && e.kind != kind) continue;
        const QString text = QStringList { e.name, e.author, e.description, e.genres.join(' ') }.join(' ');
        bool match = true;
        for (const QString& w : query.split(' ', Qt::SkipEmptyParts)) match &= text.contains(w, Qt::CaseInsensitive);
        if (!match) continue;
        const bool here = e.platforms.isEmpty() || e.platforms.contains(platform());
        QStringList meta;
        meta << (e.kind == QStringLiteral("pack") ? QStringLiteral("Pack") : e.kind == QStringLiteral("vst") ? QStringLiteral("VST3 plugin") : QStringLiteral("Halfstar plugin"));
        if (!e.author.isEmpty()) meta << e.author;
        if (!e.version.isEmpty()) meta << e.version;
        if (e.size > 0) meta << QLocale().formattedDataSize(e.size, 0);
        if (e.kind == QStringLiteral("vst")) meta << (e.openSource ? QStringLiteral("free, open source") : e.free ? QStringLiteral("free") : QStringLiteral("paid"));
        out << QVariantMap { { "id", e.id }, { "name", e.name }, { "meta", meta.join(QStringLiteral("  ·  ")) }, { "description", e.description }, { "genres", e.genres.join(QStringLiteral(", ")) },
                             { "license", e.license }, { "icon", !e.icon.isEmpty() ? e.icon : e.kind == QStringLiteral("pack") ? QStringLiteral("wave") : QStringLiteral("plugin") },
                             { "color", !e.color.isEmpty() ? e.color : e.kind == QStringLiteral("pack") ? QStringLiteral("#3fa67a") : e.kind == QStringLiteral("vst") ? QStringLiteral("#8d96a5") : QStringLiteral("#8f66cc") },
                             { "installable", e.installable() }, { "available", here }, { "installed", !installed.isEmpty() }, { "update", !installed.isEmpty() && !e.version.isEmpty() && installed != e.version },
                             { "progress", reg.progress(e.id) }, { "hasPage", !e.page.isEmpty() } };
    }
    return out;
}

void CommunityController::refresh() { m_message.clear(); Registry::instance().refresh(); }

void CommunityController::install(const QString& id) {
    const auto* e = Registry::instance().find(id);
    if (!e) return;
    // packs are files only; a plugin is a program
    if (e->kind == QStringLiteral("plugin") &&
        QMessageBox::question(nullptr, QStringLiteral("Install a plugin"),
                              QStringLiteral("“%1” by %2 is a program: it runs with the same rights as Halfstar Studio. Install it only if you trust its author.").arg(e->name, e->author),
                              QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Ok) return;
    m_message.clear();
    Registry::instance().install(id, [this](bool ok, const QString& message) {
        m_message = message;
        if (ok) PluginManager::instance().setRestartRequired();
        emit changed();
    });
}

void CommunityController::uninstall(const QString& id) {
    QString error;
    if (Registry::instance().uninstall(id, &error)) PluginManager::instance().setRestartRequired();
    m_message = error;
    emit changed();
}

void CommunityController::openPage(const QString& id) {
    if (const auto* e = Registry::instance().find(id); e && e->page.startsWith(QStringLiteral("https://"))) QDesktopServices::openUrl(QUrl(e->page));
}

void CommunityController::contribute() { QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/HalfstarNetwork/Halfstar-Studio/tree/main/docs/registry"))); }

} // namespace halfstar

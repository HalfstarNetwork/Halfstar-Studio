#include "ProjectFilesController.h"
#include "core/App.h"
#include "core/ProjectFiles.h"

#include <QCursor>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QInputDialog>
#include <QMessageBox>

namespace halfstar {

ProjectFilesController::ProjectFilesController(QObject* parent) : QObject(parent) {
    connect(&App::get(), &App::projectReplaced, this, [this] {
        emit missingChanged();
        if (!missing().isEmpty()) emit missingFound();
    });
}

QVariantList ProjectFilesController::missing() const {
    QStringList lost;
    { auto g = App::get().project().lock(); lost = files::missing(App::get().project()); }
    QVariantList out;
    for (const QString& f : lost)
        out << QVariantMap { { "name", QFileInfo(f).fileName() }, { "folder", QDir::toNativeSeparators(QFileInfo(f).path()) } };
    return out;
}

QString ProjectFilesController::searchFolder() {
    auto& a = App::get();
    const QString folder = QFileDialog::getExistingDirectory(nullptr, QStringLiteral("Where could these sounds be?"));
    if (folder.isEmpty()) return {};
    QStringList lost;
    { auto g = a.project().lock(); lost = files::missing(a.project()); }
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const auto places = files::find(lost, { folder });
    QGuiApplication::restoreOverrideCursor();
    if (places.isEmpty()) return QStringLiteral("None of them is in this folder.");
    { auto g = a.project().lock(); for (auto it = places.constBegin(); it != places.constEnd(); ++it) a.project().replaceFile(it.key(), it.value()); }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Find missing sounds"));
    emit missingChanged();
    const int found = int(places.size()), left = int(lost.size()) - found;
    return left ? QStringLiteral("%1 found, %2 still missing.").arg(found).arg(left) : QStringLiteral("All the sounds were found.");
}

void ProjectFilesController::saveAsTemplate() {
    auto& a = App::get();
    QString title;
    { auto g = a.project().lock(); title = a.project().title; }
    bool ok = false;
    const QString name = QInputDialog::getText(nullptr, QStringLiteral("Save as a template"),
                                               QStringLiteral("New projects can start from this one, with its tracks, sounds, effects and clips.\n\nName of the template:"),
                                               QLineEdit::Normal, title, &ok).trimmed();
    if (!ok || name.isEmpty()) return;
    if (files::templateExists(name) && QMessageBox::question(nullptr, QStringLiteral("Save as a template"),
                                                             QStringLiteral("You already have a template called “%1”. Replace it?").arg(name)) != QMessageBox::Yes) return;
    a.engine().storePluginStates();
    QString err;
    if (!files::saveTemplate(a.project(), name, &err)) { QMessageBox::warning(nullptr, QStringLiteral("Save as a template"), err); return; }
    files::loadUserTemplates();
    emit templatesChanged();
    emit a.statusMessage(QStringLiteral("Template saved. Find it in New project, under Yours."));
}

bool ProjectFilesController::isUserTemplate(const QString& id) const { return files::isUserTemplate(id); }

void ProjectFilesController::removeTemplate(const QString& id) {
    if (!files::isUserTemplate(id)) return;
    if (QMessageBox::question(nullptr, QStringLiteral("Move to Recycle Bin"),
                              QStringLiteral("Move the template “%1” to the Recycle Bin? Projects made with it are not changed.").arg(QFileInfo(id).completeBaseName())) != QMessageBox::Yes) return;
    QString err;
    if (!files::trashTemplate(id, &err)) QMessageBox::warning(nullptr, QStringLiteral("Move to Recycle Bin"), err);
    emit templatesChanged();
}

} // namespace halfstar

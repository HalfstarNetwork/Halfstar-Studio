#include "Settings.h"
#include "Studio.h"
#include "core/App.h"
#include "core/Extensions.h"
#include "ui/Theme.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QFileDialog>
#include <QProcess>
#include <QSettings>
#include <QUrl>

namespace halfstar {

SettingsController::SettingsController(QObject* parent) : QObject(parent) {}

QVariant SettingsController::value(const QString& key, const QVariant& def) const { return QSettings().value(key, def); }
void SettingsController::setValue(const QString& key, const QVariant& v) { QSettings().setValue(key, v); }

QStringList SettingsController::audioDevices() const {
    QStringList l { QString() };
    l << AudioEngine::outputDevices();
    return l;
}

QStringList SettingsController::inputDevices() const {
    QStringList l { QString() };
    l << AudioEngine::inputDevices();
    return l;
}
void SettingsController::setInput(const QString& device) {
    QSettings().setValue("audio/input", device);
    App::get().engine().inputChanged();
}

QString SettingsController::audioStatus() const {
    auto& eng = App::get().engine();
    return eng.isRunning() ? QStringLiteral("Running on %1 · %2 Hz · %3 ms latency")
                                 .arg(eng.deviceName()).arg(int(eng.sampleRate())).arg(eng.latencyMs(), 0, 'f', 1)
                           : QStringLiteral("No audio output is running.");
}

bool SettingsController::pluginsInside() const { return QSettings().value("plugins/editorInside", true).toBool(); }
void SettingsController::setPluginsInside(bool on) {
    QSettings().setValue("plugins/editorInside", on);
    emit pluginsInsideChanged();
}
void SettingsController::applyCores() { App::get().engine().setCoresFromSettings(); }

QString SettingsController::applyAudio(const QString& device, int buffer, int rate) {
    QSettings s;
    s.setValue("audio/device", device);
    s.setValue("audio/buffer", buffer);
    s.setValue("audio/rate", rate);
    QString err;
    const bool ok = App::get().engine().restart(&err);
    emit audioChanged();
    return ok ? QString() : (err.isEmpty() ? QStringLiteral("The audio output could not start.") : err);
}

QVariantList SettingsController::accents() const {
    QVariantList l;
    for (const QString& n : Theme::accents()) l << QVariantMap { { "name", n }, { "color", Theme::accentColor(n, Theme::c().dark) } };
    return l;
}
void SettingsController::setAccent(const QString& name) { Theme::instance().setAccent(name); }
QString SettingsController::fontFamily() const { return QSettings().value("ui/font", QStringLiteral("Inter")).toString(); }
double SettingsController::fontSize() const { return Theme::baseFontSize(); }
void SettingsController::setFont(const QString& family, double size) { Theme::instance().setFont(family, size); }

void SettingsController::restart() {
    if (auto* studio = qobject_cast<Studio*>(parent()); studio && !studio->maybeSave()) return;
    QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
    QCoreApplication::quit();
}

void SettingsController::resetTour() {
    QSettings().setValue("ui/tourDone", false);
    emit App::get().statusMessage(QStringLiteral("The guided tour will start next time Halfstar Studio opens."));
}

QString SettingsController::folder(const QString& key) const {
    if (key == QStringLiteral("folders/projects")) return QSettings().value(key, App::projectsDir()).toString();
    if (key == QStringLiteral("export/folder")) return QSettings().value(key, App::userDir() + "/Exports").toString();
    if (key == QStringLiteral("folders/recordings")) return QSettings().value(key, App::get().engine().recordingsDir()).toString();
    return QSettings().value(key).toString();
}

QString SettingsController::pickFolder(const QString& key) {
    const QString d = QFileDialog::getExistingDirectory(nullptr, QString(), folder(key));
    if (d.isEmpty()) return {};
    QSettings().setValue(key, d);
    return d;
}

void SettingsController::openFolder(const QString& path) { QDesktopServices::openUrl(QUrl::fromLocalFile(path)); }

QVariantList SettingsController::extraPages() const {
    QVariantList l;
    for (const auto& p : Extensions::get().settingsPages) l << QVariantMap { { "name", p.name }, { "subtitle", p.subtitle } };
    return l;
}

QVariantList SettingsController::extraFields(int page) const {
    const auto& pages = Extensions::get().settingsPages;
    if (page < 0 || page >= pages.size() || !pages[page].fields) return {};
    return pages[page].fields();
}

void SettingsController::setExtra(int page, const QString& id, const QVariant& value) {
    const auto& pages = Extensions::get().settingsPages;
    if (page >= 0 && page < pages.size() && pages[page].set) pages[page].set(id, value);
}

} // namespace halfstar

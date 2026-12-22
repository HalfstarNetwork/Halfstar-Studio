#pragma once
// What a plugin may add to the interface. All of it is optional: a plugin that declares no
// option has no Options button, one without actions adds nothing to the menus.
//   Options   declared in its descriptor ("Options"), read with pluginOption()
//   Actions   a menu entry, and a button in an editor when it names a place; registered by a
//             module, or declared in the descriptor ("Actions") to open a page or a file
//   Sharing   destinations for exports and projects (SoundCloud, Google Drive...)
#include <QJsonArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <functional>
#include <memory>

namespace halfstar {

struct PluginOption {
    QString id, label, hint;
    QString kind;              // "check", "choice", "number", "text", "secret"
    QStringList choices;
    QVariant def;
    double min = 0, max = 100, step = 1;
    QString suffix;
    bool advanced = false;     // shown when asked for: most people never need it
};

struct PluginAction {
    QString plugin;            // folder name of the plugin
    QString text;
    QString icon;              // see Icons.h
    // "" = menus only; "pianoroll", "sequencer", "arrangement", "mixer", "browser": a button there too;
    // "audioclip": in the Sound menu of audio clips (App::selectedClip() is the clip)
    QString place;
    QString tip;
    std::function<void()> run;
};

QList<PluginOption> parseOptions(const QJsonArray& list);

// Value chosen by the user, or the default of the descriptor. Secrets are kept encrypted.
QVariant pluginOption(const QString& plugin, const QString& id);
void setPluginOption(const QString& plugin, const QString& id, const QVariant& value);

// ---------------------------------------------------------------------------
// Sharing
// ---------------------------------------------------------------------------
struct ShareJob {
    QString file;              // what to send
    QString title, description, genre;
    bool isPrivate = true;
    bool project = false;      // a zipped project, not music
};

class ShareTarget {
public:
    virtual ~ShareTarget() = default;
    virtual QString id() const = 0;
    virtual QString name() const = 0;      // "SoundCloud"
    virtual QString icon() const = 0;
    virtual bool takesProjects() const { return false; }
    virtual bool takesMusic() const { return true; }
    virtual bool hasPrivacy() const { return false; }     // public / private choice
    // Empty when it can be used, otherwise what is missing
    virtual QString setupHint() const { return {}; }
    virtual bool connected() const = 0;
    virtual QString account() const = 0;
    using Done = std::function<void(bool ok, const QString& message)>;   // message: address of the result, or the error
    virtual void connectAccount(Done done) = 0;
    virtual void cancelConnect() {}         // the page of the browser was closed
    virtual void disconnectAccount() = 0;
    virtual void upload(const ShareJob& job, std::function<void(double)> progress, Done done) = 0;
    virtual void cancel() {}
};

} // namespace halfstar

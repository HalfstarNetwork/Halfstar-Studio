#pragma once
// Plugin manager: discovers the plugins described by *.hsplugin files in
// <app>/Plugins and <Music>/Halfstar Studio/Plugins, and keeps track of which
// ones are enabled. Like engine plugins in Unreal, built-in plugins are
// enabled by default and can be turned off (takes effect after a restart).
#include "PluginOptions.h"

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace halfstar {

struct PluginDescriptor {
    QString name;          // folder name, unique ID ("HalfstarReverb")
    QString friendlyName;  // "Halfstar Reverb"
    QString version;
    QString category;      // Instruments, Effects, Tools, Content
    QString description;
    QString createdBy;
    QString type;          // VST3, Module, Content
    QString bundle;        // VST3: bundle name in Binaries/
    QStringList provides;  // "effect:Reverb", "tool:chords", "templates", "sounds", "presets"...
    QStringList genres;    // Content: genres it is made for
    QString menuGroup;     // Effects: heading in the "add effect" menu ("Dynamics", "Rhythm"...)
    QString defaultPreset; // Instruments and effects: preset loaded when one is added
    QString icon, color;   // Instruments and effects: how it looks in the Browser ("delay", "#8f66cc")
    QList<PluginOption> options;      // what the user can set
    QJsonObject file;      // Effects: the sound they can be given ("File")
    QJsonObject graph;     // Effects: what its graph shows (see core/EffectGraph.h)
    QJsonArray views;      // tabs drawn by QML files of the plugin (see core/Extensions.h, PluginView)
    QJsonArray actions;    // menu entries and buttons that open a page or a file
    QString soundCategory; // Sound libraries: "Drum kits", "Textures"...
    bool enabledByDefault = true;
    bool builtIn = true;   // shipped with Halfstar Studio
    bool enabled = true;   // state for this session
    QString dir;           // plugin folder

    QString binaryPath() const;            // VST3 bundle path
    QString contentDir(const QString& sub = {}) const;
};

class PluginManager {
public:
    static PluginManager& instance();
    static QString appPluginsDir();
    static QString userPluginsDir();

    // Endings of the folders of plugins that were replaced or removed while they were running
    static constexpr const char* kReplaced = ".replaced";
    static constexpr const char* kRemoved = ".removed";
    static void tidy(const QString& pluginsDir);    // at start: nothing is in use yet

    void scan();
    const QList<PluginDescriptor>& plugins() const { return m_plugins; }
    const PluginDescriptor* find(const QString& name) const;
    // First enabled plugin that provides a feature
    const PluginDescriptor* provider(const QString& feature) const;
    bool hasFeature(const QString& feature) const { return provider(feature) != nullptr; }
    QList<const PluginDescriptor*> providers(const QString& feature) const;
    // Native VST3 bundle providing e.g. "effect:Reverb" (empty if missing or disabled)
    QString nativeBundle(const QString& feature) const;
    QString defaultPreset(const QString& feature) const;

    bool isEnabledSetting(const QString& name) const; // saved state (next launch)
    void setEnabled(const QString& name, bool on);
    bool restartRequired() const { return m_restartRequired; }
    void setRestartRequired() { m_restartRequired = true; }   // something was installed or removed

private:
    PluginManager() = default;
    void scanRoot(const QString& root, bool builtIn);
    QList<PluginDescriptor> m_plugins;
    bool m_scanned = false;
    bool m_restartRequired = false;
};

} // namespace halfstar

#pragma once
// Settings (Qt Quick): reads and writes the preferences for the QML dialog
#include <QObject>
#include <QVariant>

namespace halfstar {

class SettingsController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString audioStatus READ audioStatus NOTIFY audioChanged)
    Q_PROPERTY(bool pluginsInside READ pluginsInside WRITE setPluginsInside NOTIFY pluginsInsideChanged)    // their editors: in the Instrument window
public:
    explicit SettingsController(QObject* parent = nullptr);

    Q_INVOKABLE QVariant value(const QString& key, const QVariant& def) const;
    Q_INVOKABLE void setValue(const QString& key, const QVariant& v);

    // Audio
    Q_INVOKABLE QStringList audioDevices() const;     // "" first = system default
    Q_INVOKABLE QStringList inputDevices() const;     // the same, for microphones
    Q_INVOKABLE void setInput(const QString& device);
    QString audioStatus() const;
    bool pluginsInside() const;
    void setPluginsInside(bool on);
    Q_INVOKABLE void applyCores();      // after audio/cores was changed
    Q_INVOKABLE QString applyAudio(const QString& device, int buffer, int rate);   // error message or ""

    // Appearance
    Q_INVOKABLE QVariantList accents() const;          // [{name, color}]
    Q_INVOKABLE void setAccent(const QString& name);
    Q_INVOKABLE QString fontFamily() const;
    Q_INVOKABLE double fontSize() const;
    Q_INVOKABLE void setFont(const QString& family, double size);
    Q_INVOKABLE void restart();
    Q_INVOKABLE void resetTour();

    // Folders
    Q_INVOKABLE QString folder(const QString& key) const;
    Q_INVOKABLE QString pickFolder(const QString& key);   // the new folder, or "" when cancelled
    Q_INVOKABLE void openFolder(const QString& path);

    // Pages added by plugins (MIDI...)
    Q_INVOKABLE QVariantList extraPages() const;                // [{name, subtitle}]
    Q_INVOKABLE QVariantList extraFields(int page) const;
    Q_INVOKABLE void setExtra(int page, const QString& id, const QVariant& value);

signals:
    void audioChanged();
    void pluginsInsideChanged();
};

} // namespace halfstar

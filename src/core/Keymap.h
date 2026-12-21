#pragma once
// Keyboard shortcuts of the commands: ours, those of other studios, and what the user changed.
// The interface reads them through ShortcutController ("Shortcuts" in QML).
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace halfstar {

class Keymap {
public:
    struct Command { QString id, group, name, key; };   // key: the usual one, "" when it has none
    static const QList<Command>& commands();
    static const Command* command(const QString& id);

    // "Halfstar Studio", then the studios people come from. Only keys that mean the same thing there
    static QStringList presets();
    void usePreset(const QString& name);
    QString preset() const;                             // the one in use, "" when keys were changed

    QString key(const QString& id) const { return m_keys.value(id); }
    // Gives a key to a command, "" for none. A command that had this key loses it: its id is
    // returned. The key must be allowed (see problem())
    QString set(const QString& id, const QString& key);
    void reset(const QString& id);

    // Why a key cannot be a shortcut, "" when it can: letters play notes, and the editors have theirs
    static QString problem(const QString& key);

    void load();                                        // from the settings
    void save() const;

private:
    void resolve();
    QHash<QString, QString> m_custom;                   // what differs from the usual keys
    QHash<QString, QString> m_keys;                     // of every command; no key is there twice
};

} // namespace halfstar

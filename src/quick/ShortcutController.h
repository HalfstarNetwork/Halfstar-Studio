#pragma once
// QML singleton "Shortcuts": the key of each command, to use and to change
//   T.Action { shortcut: Shortcuts.keys.save }
#include "core/Keymap.h"

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

namespace halfstar {

class ShortcutController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap keys READ keys NOTIFY changed)           // id -> "Ctrl+S", "" when there is none
    Q_PROPERTY(QVariantList commands READ commands NOTIFY changed)  // [{ id, group, name, key, usual }]
    Q_PROPERTY(QStringList presets READ presets CONSTANT)
    Q_PROPERTY(int preset READ preset NOTIFY changed)               // index, -1 when keys were changed
public:
    explicit ShortcutController(QObject* parent = nullptr);
    QVariantMap keys() const;
    QVariantList commands() const;
    QStringList presets() const { return Keymap::presets(); }
    int preset() const { return int(Keymap::presets().indexOf(m_map.preset())); }

    // For a hint: "Search" becomes "Search  (Ctrl+K)"
    Q_INVOKABLE QString withKey(const QString& text, const QString& key) const { return key.isEmpty() ? text : text + QStringLiteral("  (") + key + QLatin1Char(')'); }
    // The keys being pressed, "" while there are only Ctrl, Shift or Alt
    Q_INVOKABLE QString describe(int key, int modifiers) const;
    // Returns what to tell the user, "" when there is nothing to say
    Q_INVOKABLE QString assign(const QString& id, const QString& key);
    Q_INVOKABLE void reset(const QString& id);
    Q_INVOKABLE void usePreset(int index);

signals:
    void changed();

private:
    void apply();
    Keymap m_map;
};

} // namespace halfstar

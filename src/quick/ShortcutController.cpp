#include "ShortcutController.h"

#include <QKeySequence>

namespace halfstar {

ShortcutController::ShortcutController(QObject* parent) : QObject(parent) { m_map.load(); }

void ShortcutController::apply() {
    m_map.save();
    emit changed();
}

QVariantMap ShortcutController::keys() const {
    QVariantMap m;
    for (const auto& c : Keymap::commands()) m.insert(c.id, m_map.key(c.id));
    return m;
}

QVariantList ShortcutController::commands() const {
    QVariantList l;
    for (const auto& c : Keymap::commands())
        l << QVariantMap { { "id", c.id }, { "group", c.group }, { "name", c.name }, { "key", m_map.key(c.id) }, { "usual", m_map.key(c.id) == c.key } };
    return l;
}

QString ShortcutController::describe(int key, int modifiers) const {
    switch (key) {
    case 0: case Qt::Key_unknown: case Qt::Key_Control: case Qt::Key_Shift: case Qt::Key_Alt: case Qt::Key_AltGr: case Qt::Key_Meta:
    case Qt::Key_CapsLock: case Qt::Key_NumLock: case Qt::Key_ScrollLock: return {};
    default: break;
    }
    // Shift+Tab has a key of its own in Qt; a key of the number pad is the same as the others
    if (key == Qt::Key_Backtab) { key = Qt::Key_Tab; modifiers |= int(Qt::ShiftModifier); }
    return QKeySequence((modifiers & ~int(Qt::KeypadModifier | Qt::GroupSwitchModifier)) | key).toString(QKeySequence::PortableText);
}

QString ShortcutController::assign(const QString& id, const QString& key) {
    if (!key.isEmpty()) if (const QString why = Keymap::problem(key); !why.isEmpty()) return QStringLiteral("%1 — %2").arg(key, why);
    const QString other = m_map.set(id, key);
    apply();
    const auto* c = Keymap::command(other);
    return c ? QStringLiteral("“%1” had %2: it has no shortcut now.").arg(c->name, key) : QString();
}

void ShortcutController::reset(const QString& id) { m_map.reset(id); apply(); }
void ShortcutController::usePreset(int index) { m_map.usePreset(Keymap::presets().value(index)); apply(); }

} // namespace halfstar

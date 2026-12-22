#include "Keymap.h"

#include <QKeySequence>
#include <QSet>
#include <QSettings>
#include <utility>

namespace halfstar {

const QList<Keymap::Command>& Keymap::commands() {
    static const QList<Command> list = {
        { "play", "Transport", "Play / pause", "Space" },
        { "stop", "Transport", "Stop", "" },
        { "record", "Transport", "Record", "" },
        { "loop", "Transport", "Loop the section", "" },
        { "write", "Transport", "Write automation", "" },
        { "metronome", "Transport", "Metronome", "" },
        { "tap", "Transport", "Tap tempo", "" },
        { "capture", "Transport", "Capture what was just played", "Ctrl+Shift+C" },
        { "octaveDown", "Transport", "Letters that play: an octave lower", "Alt+PgDown" },
        { "octaveUp", "Transport", "Letters that play: an octave higher", "Alt+PgUp" },
        { "start", "Transport", "Go to the beginning", "Ctrl+Home" },
        { "end", "Transport", "Go to the end", "Ctrl+End" },
        { "previousPart", "Transport", "Previous part of the song", "Ctrl+PgUp" },
        { "nextPart", "Transport", "Next part of the song", "Ctrl+PgDown" },
        { "loopSelection", "Transport", "Loop the selected clips", "Ctrl+L" },
        { "undo", "Edit", "Undo", "Ctrl+Z" },
        { "redo", "Edit", "Redo", "Ctrl+Y" },
        { "history", "Edit", "History", "Ctrl+Alt+Z" },
        { "renameTrack", "Edit", "Rename the track", "F2" },
        { "group", "Edit", "Group the track", "Ctrl+G" },
        { "clearMutes", "Edit", "Hear every track: no mute, no solo", "Ctrl+Shift+M" },
        { "deleteGap", "Edit", "Delete the clips and close the gap", "Ctrl+Del" },
        { "zoomSelection", "Window", "Zoom to the selection, and back", "Alt+Z" },
        { "settings", "Edit", "Settings", "Ctrl+," },
        { "newProject", "Project", "New project", "Ctrl+N" },
        { "projects", "Project", "Projects", "Ctrl+Shift+O" },
        { "openFile", "Project", "Open a file", "Ctrl+O" },
        { "save", "Project", "Save", "Ctrl+S" },
        { "saveAs", "Project", "Save as a new project", "Ctrl+Shift+S" },
        { "projectInfo", "Project", "Project info", "Ctrl+I" },
        { "export", "Project", "Export", "Ctrl+E" },
        { "arrangement", "Window", "Arrangement", "F5" },
        { "sequencer", "Window", "Sequencer", "F6" },
        { "pianoroll", "Window", "Piano roll", "F7" },
        { "mixer", "Window", "Mixer", "F9" },
        { "control", "Window", "Control: macros, LFOs, MIDI", "F4" },
        { "browser", "Window", "Browser", "F8" },
        { "search", "Window", "Search sounds and instruments", "Ctrl+F" },
        { "nextTab", "Window", "Next tab", "Ctrl+Tab" },
        { "previousTab", "Window", "Previous tab", "Ctrl+Shift+Tab" },
        { "palette", "Window", "Command palette", "Ctrl+K" },
        { "plugins", "Window", "Plugins", "Ctrl+Shift+P" },
        { "help", "Window", "Getting started", "F1" },
    };
    return list;
}

const Keymap::Command* Keymap::command(const QString& id) {
    for (const Command& c : commands()) if (c.id == id) return &c;
    return nullptr;
}

// ---------------------------------------------------------------------------
// Presets
// ---------------------------------------------------------------------------
struct Preset { QString name; QHash<QString, QString> keys; };
static const QList<Preset>& presetList() {
    static const QList<Preset> list = {
        { "Halfstar Studio", {} },
        { "FL Studio", { { "export", "Ctrl+R" }, { "settings", "F10" }, { "metronome", "Ctrl+M" }, { "browser", "Alt+F8" } } },
        { "Ableton Live", { { "export", "Ctrl+Shift+R" }, { "record", "F9" }, { "renameTrack", "Ctrl+R" }, { "browser", "Ctrl+Alt+B" }, { "mixer", "Ctrl+Alt+M" } } },
        { "Logic Pro", { { "export", "Ctrl+B" }, { "redo", "Ctrl+Shift+Z" } } },
    };
    return list;
}

QStringList Keymap::presets() {
    QStringList l;
    for (const Preset& p : presetList()) l << p.name;
    return l;
}

void Keymap::usePreset(const QString& name) {
    for (const Preset& p : presetList()) if (p.name == name) { m_custom = p.keys; resolve(); return; }
}

QString Keymap::preset() const {
    for (const Preset& p : presetList()) if (p.keys == m_custom) return p.name;
    return {};
}

// ---------------------------------------------------------------------------
// Keys
// ---------------------------------------------------------------------------
QString Keymap::set(const QString& id, const QString& key) {
    const Command* c = command(id);
    if (!c) return {};
    QString other;
    if (!key.isEmpty()) for (const Command& o : commands()) if (o.id != id && m_keys.value(o.id) == key) other = o.id;
    if (!other.isEmpty()) m_custom[other] = QString();
    if (key == c->key) m_custom.remove(id); else m_custom[id] = key;
    resolve();
    return other;
}

void Keymap::reset(const QString& id) {
    if (const Command* c = command(id)) set(id, c->key);
}

// What was chosen comes first: a usual key that is taken, or that a new version brings, gives way
void Keymap::resolve() {
    m_keys.clear();
    QSet<QString> taken;
    for (const bool chosen : { true, false })
        for (const Command& c : commands()) {
            if (m_custom.contains(c.id) != chosen) continue;
            const QString key = chosen ? m_custom.value(c.id) : c.key;
            const bool free = !key.isEmpty() && !taken.contains(key);
            m_keys[c.id] = free ? key : QString();
            if (free) taken << key;
        }
}

QString Keymap::problem(const QString& key) {
    const QKeySequence seq = QKeySequence::fromString(key, QKeySequence::PortableText);
    if (seq.count() != 1) return QStringLiteral("This key cannot be used.");
    const int k = seq[0].key();
    const Qt::KeyboardModifiers mods = seq[0].keyboardModifiers();
    if (!(mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
        // Shift does not help: the keyboard piano plays with it too
        if (k > Qt::Key_Space && k < Qt::Key_Escape) return QStringLiteral("Letters and numbers alone play notes: add Ctrl or Alt.");
        static const QSet<int> editing = { Qt::Key_Escape, Qt::Key_Tab, Qt::Key_Backtab, Qt::Key_Return, Qt::Key_Enter, Qt::Key_Backspace, Qt::Key_Delete, Qt::Key_Left, Qt::Key_Right, Qt::Key_Up, Qt::Key_Down };
        if (editing.contains(k)) return QStringLiteral("The editors need this key.");
    }
    static const QHash<QString, QString> editors = {
        { "Ctrl+A", "Select all" }, { "Ctrl+C", "Copy" }, { "Ctrl+X", "Cut" }, { "Ctrl+V", "Paste" }, { "Ctrl+D", "Duplicate" }, { "Ctrl+Shift+D", "Duplicate" }, { "Ctrl+Q", "Quantize" },
        { "Alt+1", "Arrow" }, { "Alt+2", "Pencil" }, { "Alt+3", "Scissors" }, { "Alt+4", "Eraser" },
    };
    if (const auto it = editors.constFind(key); it != editors.constEnd()) return QStringLiteral("The editors use it: %1.").arg(*it);
    return {};
}

void Keymap::load() {
    m_custom.clear();
    QSettings s;
    s.beginGroup(QStringLiteral("shortcuts"));
    for (const QString& id : s.childKeys()) {
        const QString key = s.value(id).toString();
        if (command(id) && (key.isEmpty() || problem(key).isEmpty())) m_custom[id] = key;
    }
    resolve();
}

void Keymap::save() const {
    QSettings s;
    s.beginGroup(QStringLiteral("shortcuts"));
    s.remove(QString());
    for (auto it = m_custom.constBegin(); it != m_custom.constEnd(); ++it) s.setValue(it.key(), it.value());
}

} // namespace halfstar

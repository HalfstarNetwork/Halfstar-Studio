#include "NoteEffectsController.h"
#include "core/App.h"
#include "core/Extensions.h"
#include "core/Layers.h"
#include "core/NoteEffects.h"
#include "ui/TrackActions.h"

#include <QCursor>
#include <algorithm>

namespace halfstar {

NoteEffectsController::NoteEffectsController(QObject* parent) : QObject(parent) {
    connect(&App::get(), &App::projectChanged, this, &NoteEffectsController::rebuild);
}

void NoteEffectsController::setTrackId(int id) {
    if (id == m_track) return;
    m_track = id;
    setCurrent(0);
    rebuild();
}

void NoteEffectsController::setCurrent(int uid) {
    if (uid == m_current) return;
    m_current = uid;
    emit currentChanged();
}

QVariantList NoteEffectsController::types() const {
    QVariantList out;
    for (const auto& t : Extensions::get().noteEffects) out << QVariantMap { { "type", t.id }, { "name", t.name }, { "tip", t.tip }, { "icon", t.icon } };
    return out;
}

bool NoteEffectsController::full() const { return m_effects.size() >= MAX_NOTE_EFFECTS; }

void NoteEffectsController::rebuild() {
    QVariantList now;
    QString from, machine;
    int count = 0;
    {
        auto& p = App::get().project();
        auto g = p.lock();
        if (const int id = layers::source(p, m_track)) if (const Track* t = p.track(id)) from = t->name;
        count = int(layers::of(p, m_track).size());
        if (const Track* t = p.track(m_track); t && !t->machine.isEmpty()) machine = QStringLiteral("%1 · %2").arg(t->machine).arg(t->machineChannel);
        if (const Track* t = p.track(m_track))
            for (const NoteSlot& s : t->noteEffects) {
                const auto* type = notefx::find(s.type);
                now << QVariantMap { { "uid", s.uid }, { "type", s.type }, { "name", notefx::nameOf(s) }, { "icon", type ? type->icon : QStringLiteral("plugin") },
                                     { "color", type ? type->color : QStringLiteral("#7a8794") }, { "enabled", !s.bypass }, { "known", type != nullptr } };
            }
    }
    if (std::none_of(now.begin(), now.end(), [this](const QVariant& v) { return v.toMap().value(QStringLiteral("uid")).toInt() == m_current; })) setCurrent(0);
    if (now == m_effects && from == m_notesFrom && machine == m_machine && count == m_layers) return;       // the list is not made again under the mouse
    m_effects = now;
    m_notesFrom = from;
    m_machine = machine;
    m_layers = count;
    emit changed();
}

bool NoteEffectsController::edit(const QString& label, const std::function<bool(Track&)>& change) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Track* t = a.project().track(m_track);
        if (!t || !t->isInstrument() || !change(*t)) return false;
        a.project().pruneLinks();
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(label);
    return true;
}

void NoteEffectsController::add(const QString& type) {
    int uid = 0;
    const bool ok = edit(QStringLiteral("Add note effect"), [&](Track& t) {
        if (t.noteEffects.size() >= size_t(MAX_NOTE_EFFECTS) || !notefx::find(type)) return false;
        t.noteEffects.push_back(notefx::make(App::get().project(), type));
        uid = t.noteEffects.back().uid;
        return true;
    });
    if (ok) setCurrent(uid);
}

void NoteEffectsController::remove(int uid) {
    edit(QStringLiteral("Remove note effect"), [uid](Track& t) { return std::erase_if(t.noteEffects, [uid](const NoteSlot& s) { return s.uid == uid; }) > 0; });
}

void NoteEffectsController::setEnabled(int uid, bool on) {
    edit(on ? QStringLiteral("Turn note effect on") : QStringLiteral("Turn note effect off"), [&](Track& t) {
        for (NoteSlot& s : t.noteEffects) if (s.uid == uid) s.bypass = !on;
        return true;
    });
}

void NoteEffectsController::move(int uid, int before) {
    edit(QStringLiteral("Move note effect"), [&](Track& t) {
        auto& v = t.noteEffects;
        const auto it = std::find_if(v.begin(), v.end(), [uid](const NoteSlot& s) { return s.uid == uid; });
        if (it == v.end()) return false;
        const int from = int(it - v.begin()), to = std::clamp(before, 0, int(v.size()));
        if (to == from || to == from + 1) return false;
        if (to < from) std::rotate(v.begin() + to, it, it + 1);
        else std::rotate(it, it + 1, v.begin() + to);
        return true;
    });
}

void NoteEffectsController::showLayers() { showLayerMenu(m_track, QCursor::pos()); }
void NoteEffectsController::showMachines() { showMachineMenu(m_track, QCursor::pos()); }
bool NoteEffectsController::machines() const { return bool(Extensions::get().machines); }

void NoteEffectsController::writeToClips() {
    int clips = 0;
    edit(QStringLiteral("Write note effects"), [&](Track&) {
        clips = notefx::write(App::get().project(), m_track);
        return clips > 0;
    });
    emit App::get().statusMessage(clips ? QStringLiteral("The notes of %1 clip%2 were written. Undo to get the note effects back.").arg(clips).arg(clips == 1 ? "" : "s")
                                        : QStringLiteral("This track has no notes to write."));
}

} // namespace halfstar

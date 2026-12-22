#include "PadsController.h"
#include "core/App.h"
#include "core/Pads.h"
#include "core/PluginOutputs.h"
#include "ui/TrackActions.h"

#include <QFileDialog>
#include <QFileInfo>

namespace halfstar {

PadsController::PadsController(QObject* parent) : QObject(parent) {
    connect(&App::get(), &App::projectChanged, this, &PadsController::changed);
    connect(&App::get(), &App::padSelected, this, &PadsController::selectedChanged);
    connect(this, &PadsController::changed, this, &PadsController::soundsChanged);
    connect(this, &PadsController::selectedChanged, this, &PadsController::soundsChanged);
}

void PadsController::setTrackId(int id) {
    if (id == m_track) return;
    m_track = id;
    emit changed();
    emit selectedChanged();
}

int PadsController::selected() const { return App::get().selectedPad(); }
void PadsController::select(int pad) {
    App::get().selectTrack(m_track);
    App::get().selectPad(pad);
}

QVariantList PadsController::pads() const {
    QVariantList out;
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(m_track);
    if (!t || !pads::is(*t)) return out;
    for (int i = 0; i < pads::COUNT; ++i)
        out << QVariantMap { { "name", pads::name(*t, i) }, { "note", noteName(pads::keyOf(i)) }, { "empty", pads::path(*t, i).isEmpty() },
                             { "count", int(pads::sounds(*t, i).size()) }, { "apart", outputs::find(App::get().project(), m_track, i + 1) != 0 } };
    return out;
}

QVariantList PadsController::params() const {
    QVariantList out;
    const auto& infos = instrumentParams(InstrumentType::DrumPads);
    for (int i = 0; i < PadP::Count; ++i) {
        const int n = pads::param(selected(), i);
        const ParamInfo& p = infos[size_t(n)];
        out << QVariantMap { { "id", QStringLiteral("tr/%1/p/%2").arg(m_track).arg(n) }, { "name", p.name }, { "label", p.name.section(QStringLiteral(" · "), 0, 0) },
                             { "kind", p.kind == ParamKind::Bool ? "toggle" : p.kind == ParamKind::Choice ? "choice" : "knob" }, { "choices", p.choices } };
    }
    return out;
}

void PadsController::play(int pad, bool on) { App::get().engine().liveNote(m_track, pads::keyOf(pad), on ? 0.85f : 0.f, on, true); }

void PadsController::loadDialog() {
    QString folder;
    { auto g = App::get().project().lock(); if (const Track* t = App::get().project().track(m_track)) if (const QString f = pads::path(*t, selected()); !f.isEmpty()) folder = QFileInfo(f).absolutePath(); }
    const QString f = QFileDialog::getOpenFileName(nullptr, QStringLiteral("Choose a sound"), folder, QStringLiteral("Audio (*.wav *.mp3 *.flac *.ogg *.aif *.aiff)"));
    if (!f.isEmpty()) setPadSound(m_track, selected(), f);
}

void PadsController::setSound(int pad, const QString& item) { if (isSoundItem(item)) setPadSound(m_track, pad, item); }
void PadsController::clear(int pad) { setPadSound(m_track, pad, QString()); }

void PadsController::swap(int a, int b) {
    auto& app = App::get();
    { auto g = app.project().lock(); pads::swap(app.project(), m_track, a, b); }
    app.selectPad(b);
    app.notifyChanged(true);
    emit app.notesChanged(0);
    app.commit(QStringLiteral("Move a pad"));
}

QStringList PadsController::paths() const {
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(m_track);
    return t && pads::is(*t) ? pads::sounds(*t, selected()) : QStringList();
}

QStringList PadsController::sounds() const {
    QStringList out;
    for (const QString& f : paths()) out << QFileInfo(f).completeBaseName();
    return out;
}

void PadsController::addSounds(const QStringList& items) {
    QStringList all = paths();
    const bool first = all.isEmpty();
    for (const QString& item : items) if (isSoundItem(item)) all << item;
    if (all.size() > pads::MOST) emit App::get().statusMessage(QStringLiteral("A pad has eight sounds at the most."));
    if (!all.isEmpty()) setPadSounds(m_track, selected(), all.mid(0, pads::MOST), first ? QStringLiteral("Sound of a pad") : QStringLiteral("Add a sound to the pad"));
}

void PadsController::addDialog() {
    const QStringList now = paths();
    addSounds(QFileDialog::getOpenFileNames(nullptr, QStringLiteral("Add sounds to the pad"), now.isEmpty() ? QString() : QFileInfo(now.back()).absolutePath(), QStringLiteral("Audio (*.wav *.mp3 *.flac *.ogg *.aif *.aiff)")));
}

void PadsController::removeSound(int index) {
    QStringList all = paths();
    if (index < 0 || index >= all.size()) return;
    all.removeAt(index);
    setPadSounds(m_track, selected(), all, QStringLiteral("Remove a sound of the pad"));
}

void PadsController::advance(int index) {
    QStringList all = paths();
    if (index < 1 || index >= all.size()) return;
    all.swapItemsAt(index, index - 1);
    setPadSounds(m_track, selected(), all, QStringLiteral("Order of the sounds"));
}

int PadsController::pick() const {
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(m_track);
    return t ? pads::pick(*t, selected()) : 0;
}

void PadsController::setPick(int pick) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Track* t = a.project().track(m_track);
        if (!t || !pads::is(*t) || pads::pick(*t, selected()) == pick) return;
        pads::setPick(*t, selected(), pick);
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Which sound a hit plays"));
}

void PadsController::showOutputs() {
    std::vector<std::pair<int, QString>> all;
    {
        auto& p = App::get().project();
        auto g = p.lock();
        const Track* t = p.track(m_track);
        if (!t || !pads::is(*t)) return;
        for (int i = 0; i < pads::COUNT; ++i) if (!pads::path(*t, i).isEmpty() || outputs::find(p, m_track, i + 1)) all.push_back({ i + 1, pads::name(*t, i) });
    }
    if (all.empty()) emit App::get().statusMessage(QStringLiteral("Put a sound on a pad first."));
    else showOutputMenu(m_track, all, QStringLiteral("It has a track of its own, under the drum pads: its fader and its effects are in the Mixer."));
}

QStringList PadsController::kits() const {
    QStringList l;
    for (const auto& k : pads::kits()) l << k.name;
    return l;
}

void PadsController::loadKit(int index) {
    const auto all = pads::kits();
    if (index < 0 || index >= all.size()) return;
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Track* t = a.project().track(m_track);
        if (!t || !pads::is(*t)) return;
        pads::loadKit(*t, all[index].plugin);
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Kit: %1").arg(all[index].name));
}

} // namespace halfstar

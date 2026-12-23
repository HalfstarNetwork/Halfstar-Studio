#include "PadsController.h"
#include "core/App.h"
#include "core/DrumTuning.h"
#include "core/OwnKits.h"
#include "core/Pads.h"
#include "core/PluginOutputs.h"
#include "ui/TrackActions.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QSettings>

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

// ---------------------------------------------------------------------------
// Kits
// ---------------------------------------------------------------------------
QStringList PadsController::kits() const {
    QStringList l = ownkits::list();
    for (const auto& k : pads::kits()) l << k.name;
    return l;
}

void PadsController::change(const QString& label, const std::function<bool(Track&)>& fn) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Track* t = a.project().track(m_track);
        if (!t || !pads::is(*t) || !fn(*t)) return;
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(label);
}

void PadsController::loadKit(int index) {
    const QStringList mine = ownkits::list();
    if (index >= 0 && index < mine.size()) {
        const QString name = mine[index];
        // Read before the song is held
        Track kit;
        QString error;
        if (!ownkits::load(name, kit, &error)) { emit App::get().statusMessage(QStringLiteral("“%1” could not be opened: %2").arg(name, error)); return; }
        change(QStringLiteral("Kit: %1").arg(name), [&](Track& t) { t.params = kit.params; t.padSamples = kit.padSamples; t.padMore = kit.padMore; return true; });
        return;
    }
    const auto packs = pads::kits();
    index -= int(mine.size());
    if (index >= 0 && index < packs.size()) change(QStringLiteral("Kit: %1").arg(packs[index].name), [&](Track& t) { pads::loadKit(t, packs[index].plugin); return true; });
}

void PadsController::saveKit() {
    auto& a = App::get();
    Track kit;
    {
        auto g = a.project().lock();
        const Track* t = a.project().track(m_track);
        if (!t || !pads::is(*t)) return;
        kit = *t;
    }
    if (pads::empty(kit)) { emit a.statusMessage(QStringLiteral("Put a sound on a pad first.")); return; }
    const QString title = QStringLiteral("Keep this kit");
    bool ok = false;
    const QString name = QInputDialog::getText(nullptr, title, QStringLiteral("The sounds of the pads and their settings, for any song.\n\nName:"), QLineEdit::Normal, kit.name, &ok).trimmed();
    if (!ok || name.isEmpty()) return;
    if (ownkits::exists(name) && QMessageBox::question(nullptr, title, QStringLiteral("You already have a kit called “%1”. Replace it?").arg(name)) != QMessageBox::Yes) return;
    QString error;
    if (!ownkits::save(kit, name, &error)) { QMessageBox::warning(nullptr, title, error); return; }
    emit kitsChanged();
    emit a.statusMessage(QStringLiteral("“%1” is kept, with its sounds. It is at the top of the list of kits.").arg(name));
}

static const QString kFolder = QStringLiteral("pads/folder");

void PadsController::folderKit(const QString& folder, bool shuffled) {
    if (folder.isEmpty()) return;
    Track kit;
    if (!ownkits::fromFolder(folder, kit, shuffled)) {
        emit App::get().statusMessage(QStringLiteral("No kick, snare or hat could be told by its name in this folder."));
        return;
    }
    QSettings().setValue(kFolder, folder);
    change(QStringLiteral("Kit: %1").arg(QFileInfo(folder).fileName()), [&](Track& t) { t.params = kit.params; t.padSamples = kit.padSamples; t.padMore = kit.padMore; return true; });
}

void PadsController::tune() {
    auto& a = App::get();
    Track kit;
    int root;
    ScaleType scale;
    {
        auto g = a.project().lock();
        const Track* t = a.project().track(m_track);
        if (!t || !pads::is(*t)) return;
        kit = *t;
        root = a.project().scaleRoot;
        scale = a.project().scale;
    }
    if (scale == ScaleType::None) { emit a.statusMessage(QStringLiteral("Choose the key of the song first: Scale, in the Piano roll.")); return; }
    QStringList moved;
    const auto tuned = drumtuning::toKey(kit, root, scale);
    change(QStringLiteral("Drums in tune"), [&](Track& t) {
        for (const auto& d : tuned) {
            float& pitch = t.params[size_t(pads::param(d.pad, PadP::Pitch))];
            if (std::abs(pitch - d.pitch) < 0.05f) continue;
            moved << QStringLiteral("%1 %2%3").arg(pads::name(t, d.pad), d.pitch > 0 ? QStringLiteral("+") : QString()).arg(d.pitch, 0, 'f', 1);
            pitch = d.pitch;
        }
        return !moved.isEmpty();
    });
    emit a.statusMessage(!moved.isEmpty() ? QStringLiteral("In tune with the song: %1.").arg(moved.join(QStringLiteral(", ")))
                                          : tuned.empty() ? QStringLiteral("These drums have no clear note.") : QStringLiteral("These drums are already in tune with the song."));
}

void PadsController::showKitMenu() {
    QMenu m;
    m.addAction(QStringLiteral("Tune the drums to the song"), [this] { tune(); });
    m.addSeparator();
    m.addAction(QStringLiteral("Keep this kit…"), [this] { saveKit(); });
    m.addSeparator();
    const QString last = QSettings().value(kFolder).toString();
    m.addAction(QStringLiteral("Kit from a folder…"), [this, last] { folderKit(QFileDialog::getExistingDirectory(nullptr, QStringLiteral("A folder of drums"), last), false); });
    if (!last.isEmpty() && QFileInfo(last).isDir())
        m.addAction(QStringLiteral("Other drums of “%1”, by chance").arg(menuText(QFileInfo(last).fileName())), [this, last] { folderKit(last, true); });
    if (const QStringList mine = ownkits::list(); !mine.isEmpty()) {
        m.addSeparator();
        QMenu* gone = m.addMenu(QStringLiteral("Delete a kit of mine"));
        for (const QString& name : mine)
            gone->addAction(menuText(name), [this, name] {
                if (QMessageBox::question(nullptr, QStringLiteral("Delete a kit"), QStringLiteral("“%1” goes to the trash with its sounds. Songs that use it would miss them. Delete it?").arg(name)) != QMessageBox::Yes) return;
                const bool ok = ownkits::trash(name);
                emit kitsChanged();
                emit App::get().statusMessage(ok ? QStringLiteral("“%1” is in the trash.").arg(name) : QStringLiteral("“%1” could not be deleted.").arg(name));
            });
    }
    m.exec(QCursor::pos());
}

void PadsController::browse(int step) {
    QStringList all = paths();
    const int pad = selected();
    if (all.isEmpty()) return;
    const QString next = ownkits::neighbour(all.front(), step);
    if (next.isEmpty()) { emit App::get().statusMessage(QStringLiteral("There is no other sound of its kind in its folder.")); return; }
    all.front() = next;
    setPadSounds(m_track, pad, all, QStringLiteral("Sound of a pad"));
    play(pad, true);
    play(pad, false);
}

} // namespace halfstar

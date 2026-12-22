#include "Controllers.h"
#include "EffectGraphItem.h"
#include "audio/Sample.h"
#include "core/Gestures.h"
#include "core/Modulation.h"
#include "core/NoteEffects.h"
#include "core/ParamHelp.h"
#include "core/App.h"
#include "core/Chains.h"
#include "core/Freeze.h"
#include "ui/PluginLook.h"
#include "ui/TrackActions.h"
#include "core/PluginManager.h"
#include "core/Presets.h"
#include "vst/PluginScanner.h"

#include <QCursor>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QJsonArray>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QUrl>
#include <algorithm>
#include <functional>

namespace halfstar {

// ===========================================================================
// Params
// ===========================================================================
QString ParamBridge::help(const QString& name, const QString& group) const { return paramHelp(name, group); }
ParamBridge::ParamBridge(QObject* parent) : QObject(parent) {
    connect(&App::get(), &App::projectChanged, this, [this] { ++m_revision; emit revisionChanged(); });
}

static QVariantList describe(const std::vector<ParamInfo>& infos, const QString& prefix) {
    QVariantList out;
    for (size_t i = 0; i < infos.size(); ++i) {
        const ParamInfo& p = infos[i];
        const QString kind = p.kind == ParamKind::Bool ? QStringLiteral("toggle")
                           : p.kind == ParamKind::Choice ? QStringLiteral("choice") : p.unit == QStringLiteral("track") ? QStringLiteral("track") : QStringLiteral("knob");
        out << QVariantMap{ { "id", prefix + QString::number(i) }, { "name", p.name }, { "kind", kind },
                            { "choices", p.choices }, { "group", p.group.isEmpty() ? QStringLiteral("Settings") : p.group },
                            { "help", p.help.isEmpty() ? paramHelp(p.name, p.group) : p.help } };
    }
    return out;
}

QVariantList ParamBridge::knobsOf(const QString& prefix) {
    auto& p = App::get().project();
    auto g = p.lock();
    const auto* exposed = p.pluginParams(prefix);
    if (!exposed) return {};
    std::vector<ParamInfo> infos;
    for (const auto& e : *exposed) infos.push_back(e.info());
    QVariantList out = describe(infos, prefix);
    for (qsizetype i = 0; i < out.size(); ++i) {     // known by the number the plugin gave them
        QVariantMap m = out[i].toMap();
        m["id"] = prefix + QString::number((*exposed)[size_t(i)].id);
        out[i] = m;
    }
    return out;
}

QVariantList ParamBridge::effectParams(int type, const QString& prefix) const {
    if (type < 0 || EffectType(type) == EffectType::Vst3) return {};
    return describe(halfstar::effectParams(EffectType(type)), prefix);
}
QVariantList ParamBridge::instrumentParams(int type, const QString& prefix) const {
    if (type < 0 || InstrumentType(type) == InstrumentType::Vst3) return {};
    return describe(halfstar::instrumentParams(InstrumentType(type)), prefix);
}

QVariantList ParamBridge::noteEffectParams(const QString& type, const QString& prefix) const { return describe(notefx::paramsOf(type), prefix); }
QVariantList ParamBridge::lfoParams(const QString& prefix) const { return describe(modulation::lfoParams(), prefix); }

QVariantList ParamBridge::sidechainTracks(const QString& prefix) const {
    const int self = prefix.section('/', 1, 1).toInt();
    QVariantList out { QVariantMap { { "number", 0 }, { "name", QStringLiteral("None") } } };
    auto& p = App::get().project();
    auto g = p.lock();
    for (size_t i = 0; i < p.tracks.size(); ++i)
        if (p.tracks[i].id != self) out << QVariantMap { { "number", int(i + 1) }, { "name", QStringLiteral("%1 · %2").arg(i + 1).arg(p.tracks[i].name) } };
    return out;
}

QVariantMap ParamBridge::soundMap(int type) const {
    const auto* plugin = type < 0 ? nullptr : PluginManager::instance().provider(nativeProvides(InstrumentType(type)));
    if (!plugin || plugin->graph.value("Kind").toString() != QStringLiteral("sound")) return {};
    const auto& infos = halfstar::instrumentParams(InstrumentType(type));
    const auto number = [&](const char* role) {
        const auto it = std::find_if(infos.begin(), infos.end(), [&](const ParamInfo& p) { return p.name == plugin->graph.value(QLatin1String(role)).toString(); });
        return it == infos.end() ? -1 : int(it - infos.begin());
    };
    return { { "position", number("Position") }, { "spread", number("Spread") } };
}

QVariantList ParamBridge::waves(int type) const {
    QVariantList out;
    const auto* plugin = type < 0 ? nullptr : PluginManager::instance().provider(nativeProvides(InstrumentType(type)));
    if (!plugin || plugin->graph.value("Kind").toString() != QStringLiteral("wave")) return out;
    const auto& infos = halfstar::instrumentParams(InstrumentType(type));
    for (const QJsonValue v : plugin->graph.value("Waves").toArray()) {
        const auto it = std::find_if(infos.begin(), infos.end(), [&](const ParamInfo& p) { return p.name == v.toObject().value("Position").toString(); });
        out << QVariantMap { { "name", v.toObject().value("Name").toString() }, { "position", it == infos.end() ? -1 : int(it - infos.begin()) } };
    }
    return out;
}

double ParamBridge::value(const QString& id) const {
    auto& p = App::get().project();
    auto g = p.lock();
    ParamRef r = resolveParam(p, id);
    return r.valid() ? *r.value : 0.0;
}

void ParamBridge::setValue(const QString& id, double v, bool commit) {
    QString name;
    {
        auto& p = App::get().project();
        auto g = p.lock();
        ParamRef r = resolveParam(p, id);
        if (!r.valid()) return;
        Gestures::instance().set(id, float(v), !commit);
        name = r.info.name;
    }
    emit paramEdited(id);
    if (commit) Gestures::instance().release(id);
    if (commit) App::get().commit(QStringLiteral("Adjust %1").arg(name));
}

// The parameter vector behind a prefix: "fx/<track>/<uid>/", "nf/<track>/<uid>/" or "tr/<track>/p/"
static std::vector<float>* paramVector(Project& p, const QString& prefix) {
    const QStringList parts = prefix.split('/', Qt::SkipEmptyParts);
    if (parts.size() >= 3 && parts[0] == QLatin1String("fx")) {
        EffectSlot* e = p.effect(parts[1].toInt(), parts[2].toInt());
        return e ? &e->params : nullptr;
    }
    if (parts.size() >= 3 && parts[0] == QLatin1String("nf")) {
        NoteSlot* s = p.noteEffect(parts[1].toInt(), parts[2].toInt());
        return s ? &s->params : nullptr;
    }
    if (parts.size() >= 3 && parts[0] == QLatin1String("tr") && parts[2] == QLatin1String("p")) {
        Track* t = p.track(parts[1].toInt());
        return t ? &t->params : nullptr;
    }
    return nullptr;
}

QVariantList ParamBridge::presets(const QString& kind) const {
    QVariantList out;
    for (const auto& pr : presets::list(kind))
        out << QVariantMap{ { "name", pr.name }, { "factory", pr.factory }, { "favorite", pr.favorite }, { "library", pr.library } };
    return out;
}

QString ParamBridge::currentPreset(const QString& prefix, const QString& kind) const {
    std::vector<float> now;
    {
        auto& p = App::get().project();
        auto g = p.lock();
        if (const auto* v = paramVector(p, prefix)) now = *v;
    }
    for (const auto& pr : presets::list(kind)) {
        // what the preset sets is what is there now
        const bool same = !pr.values.empty() && std::all_of(pr.values.begin(), pr.values.end(), [&](const auto& v) {
            return v.first >= 0 && v.first < int(now.size()) && std::abs(now[size_t(v.first)] - v.second) <= 1e-3f * std::max(1.f, std::abs(v.second));
        });
        if (same) return pr.name;
    }
    return {};
}

void ParamBridge::applyPreset(const QString& prefix, const QString& kind, const QString& name) {
    auto pr = presets::find(kind, name);
    if (!pr) return;
    auto& a = App::get();
    {
        auto g = a.project().lock();
        if (auto* v = paramVector(a.project(), prefix)) presets::apply(*pr, *v);
    }
    a.commit(QStringLiteral("Preset %1").arg(name));
    emit a.projectChanged();
}

void ParamBridge::savePreset(const QString& prefix, const QString& kind) {
    bool ok = false;
    const QString name = QInputDialog::getText(nullptr, QStringLiteral("Save preset"), QStringLiteral("Preset name:"), QLineEdit::Normal,
                                               QString(), &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    std::vector<float> values;
    {
        auto& p = App::get().project();
        auto g = p.lock();
        if (auto* v = paramVector(p, prefix)) values = *v;
    }
    QString err;
    if (!presets::save(kind, name.trimmed(), values, &err)) QMessageBox::warning(nullptr, QStringLiteral("Save preset"), err);
    emit presetsChanged();
}

void ParamBridge::removePreset(const QString& kind, const QString& name) {
    if (auto pr = presets::find(kind, name); pr && !pr->factory) presets::remove(*pr);
    emit presetsChanged();
}

void ParamBridge::setFavorite(const QString& kind, const QString& name, bool on) {
    if (auto pr = presets::find(kind, name)) presets::setFavorite(*pr, on);
    emit presetsChanged();
}

// ===========================================================================
// Mixer
// ===========================================================================
MixerController::MixerController(QObject* parent) : QObject(parent) {
    connect(&App::get(), &App::projectReplaced, this, [this] { setBare(false); });
    auto& a = App::get();
    connect(&App::get(), &App::effectAdded, this, [this](int trackId, int uid) {
        if (trackId != App::get().selectedTrack()) return;
        m_current = uid;
        rebuild();
    });
    connect(&a, &App::projectChanged, this, &MixerController::rebuild);
    // Another project has other tracks: the copy forgets which one drove it
    connect(&a, &App::projectReplaced, this, [this] {
        if (const int side = m_copied.uid ? sidechainParam(m_copied.type) : -1; side >= 0 && size_t(side) < m_copied.params.size()) m_copied.params[size_t(side)] = 0;
        m_copied.other.clear();
        m_copied.onB = false;
    });
    connect(&a, &App::trackSelected, this, [this] { m_current = -1; rebuild(); });
    rebuild();
}

int MixerController::trackId() const { return App::get().selectedTrack(); }
bool MixerController::isMaster() const { return App::get().selectedTrack() == MASTER_ID; }
bool MixerController::frozen() const {
    auto& p = App::get().project();
    auto g = p.lock();
    const Track* t = p.track(App::get().selectedTrack());
    return t && !t->frozen.isEmpty();
}
void MixerController::unfreeze() { freeze::thaw(App::get().selectedTrack()); }
QString MixerController::trackName() const {
    auto& p = App::get().project();
    auto g = p.lock();
    const Track* t = p.track(App::get().selectedTrack());
    return t ? t->name : QString();
}

void MixerController::setCurrentEffect(int uid) {
    if (uid == m_current) return;
    m_current = uid;
    emit currentChanged();
}

// What the editor of an effect shows when it takes a file
static QVariantMap soundOf(const EffectSlot& e) {
    const auto* plugin = e.type == EffectType::Vst3 ? nullptr : PluginManager::instance().provider(nativeProvides(e.type));
    if (!plugin || plugin->file.isEmpty()) return {};
    return { { "title", plugin->file.value("Title").toString() }, { "tip", plugin->file.value("Tip").toString() }, { "file", e.file }, { "name", QFileInfo(e.file).completeBaseName().left(32) },
             { "lost", !e.file.isEmpty() && !QFileInfo::exists(e.file) } };
}

void MixerController::rebuild() {
    auto& a = App::get();
    const int track = a.selectedTrack();
    a.engine().measureLoudness(track);
    if (m_bareOn && a.engine().bareTrack() != track) { a.engine().playBare(-1, 0); m_bareOn = false; }
    m_effects.clear();
    m_outputs.clear();
    m_sends.clear();
    m_sendTargets.clear();
    m_outputIndex = 0;
    m_delay = 0;
    bool currentFound = false;
    {
        auto g = a.project().lock();
        const Track* t = a.project().track(track);
        if (t) {
            for (auto& e : t->effects) {
                const PluginLook look = PluginLook::ofFeature(nativeProvides(e.type));
                m_effects << QVariantMap{ { "uid", e.uid },
                                          { "name", e.type == EffectType::Vst3 ? e.pluginName : effectName(e.type) },
                                          { "icon", look.icon }, { "color", look.color },
                                          { "enabled", !e.bypass }, { "trim", double(e.trim) },
                                          { "part", int(e.part) }, { "amount", double(e.amount) },
                                          { "type", int(e.type) },
                                          { "vst", e.type == EffectType::Vst3 },
                                          { "sound", soundOf(e) },
                                          { "graph", EffectGraphItem::kindOf(int(e.type)) },
                                          { "compared", !e.other.empty() }, { "onB", e.onB },
                                          { "kind", e.type == EffectType::Vst3 ? QString() : presets::kindFor(e.type) } };
                if (e.uid == m_current) currentFound = true;
            }
            if (track != MASTER_ID) {
                // Outputs and sends: the master, or any bus that does not already lead back here
                QMap<int, QString> names;
                m_outputs << QVariantMap{ { "id", 0 }, { "name", QStringLiteral("Master") } };
                for (size_t i = 0; i < a.project().tracks.size(); ++i) {
                    const Track& o = a.project().tracks[i];
                    names[o.id] = o.name;
                    if (o.kind == TrackKind::Bus && !o.outputOf && !a.project().leadsTo(o.id, track)) {
                        const QString label = QStringLiteral("%1 · %2").arg(i + 1).arg(o.name);
                        if (o.id == t->output) m_outputIndex = int(m_outputs.size());
                        m_outputs << QVariantMap{ { "id", o.id }, { "name", label } };
                        if (!std::any_of(t->sends.begin(), t->sends.end(), [&o](const Send& s) { return s.target == o.id; }))
                            m_sendTargets << QVariantMap{ { "id", o.id }, { "name", label } };
                    }
                }
                if (t->output == NO_OUTPUT) m_outputIndex = int(m_outputs.size());
                m_outputs << QVariantMap{ { "id", NO_OUTPUT }, { "name", QStringLiteral("Nowhere (sidechain only)") } };
                for (auto& s : t->sends)
                    m_sends << QVariantMap{ { "target", s.target }, { "name", names.value(s.target, QString::number(s.target)) },
                                            { "param", QStringLiteral("tr/%1/send/%2").arg(track).arg(s.target) }, { "pre", s.pre } };
                m_delay = double(t->delay);
            }
        }
    }
    if (!currentFound) m_current = m_effects.isEmpty() ? -1 : m_effects.first().toMap().value("uid").toInt();
    emit changed();
    emit currentChanged(); // also when addEffect() already chose the new effect
}

void MixerController::addEffect(int type) { addEffectItem(nativeProvides(EffectType(type))); }
void MixerController::addEffectItem(const QString& item) { addEffectToTrack(App::get().selectedTrack(), item); }

QVariantMap MixerController::loudness() const {
    const auto l = App::get().engine().loudness();
    const auto text = [](float v) { return v <= -70.f ? QStringLiteral("–") : QString::number(v, 'f', 1).replace(QLatin1Char('-'), QChar(0x2212)); };
    return { { "now", text(l.shortTerm) }, { "song", text(l.integrated) }, { "peak", text(l.truePeak) }, { "over", l.truePeak > 0.f } };
}

static QString titleOf(const EffectSlot& e) { return e.type == EffectType::Vst3 ? e.pluginName : effectName(e.type); }

void MixerController::showAddEffectMenu() {
    QMenu menu;
    // Every native effect, from the enabled plugins
    // grouped by what they do, in the order of a mixing chain
    QStringList order = { "Tone", "Dynamics", "Drive and character", "Space", "Rhythm" };
    QMap<QString, QList<EffectType>> groups;
    for (const EffectType et : nativeEffects()) {
        const auto* plugin = PluginManager::instance().provider(nativeProvides(et));
        const QString group = plugin && !plugin->menuGroup.isEmpty() ? plugin->menuGroup : QStringLiteral("Other");
        if (!order.contains(group)) order << group;
        groups[group] << et;
    }
    for (const QString& group : order) {
        if (!groups.contains(group)) continue;
        menu.addAction(group.toUpper())->setEnabled(false);
        for (const EffectType et : groups[group]) {
            const auto* plugin = PluginManager::instance().provider(nativeProvides(et));
            QAction* act = menu.addAction(effectName(et), [this, et] { addEffect(int(et)); });
            if (plugin) act->setToolTip(plugin->description);
        }
    }
    menu.setToolTipsVisible(true);
    menu.addSeparator();
    if (m_copied.uid) menu.addAction(QStringLiteral("Paste %1").arg(titleOf(m_copied)), [this] { pasteEffect(); });
    menu.addAction(QStringLiteral("Installed plugin (VST3, VST2)…"), [this] {
        QStringList names;
        QList<PluginDescription> fxs;
        auto& scanner = PluginScanner::instance();
        scanner.refresh();
        for (auto& d : scanner.list()) if (!d.instrument) { fxs << d; names << (d.format == QStringLiteral("VST3") ? d.name : d.name + QStringLiteral(" (VST2)")); }
        if (fxs.isEmpty()) {
            QMessageBox::information(nullptr, QStringLiteral("Installed plugins"),
                                     scanner.running() ? QStringLiteral("Your plugins are being looked at, in the background. Try again in a moment.")
                                                       : PluginHost::available() ? QStringLiteral("No effect found in:\n") + PluginHost::searchPaths().join("\n")
                                                             : QStringLiteral("This build cannot load plugins."));
            return;
        }
        bool ok;
        const QString pick = QInputDialog::getItem(nullptr, QStringLiteral("Installed effect"), QStringLiteral("Plugin:"), names, 0, false, &ok);
        if (!ok) return;
        const auto& d = fxs[names.indexOf(pick)];
        addEffectItem(QStringLiteral("vst3fx:%1|%2").arg(d.path, d.name));
    });
    menu.exec(QCursor::pos());
}

// Effects copied from a track, to be pasted on another
static QJsonObject s_copiedChain;

static void applyChain(const QString& name, const std::vector<EffectSlot>& effects, const QStringList& missing, bool replace) {
    auto& a = App::get();
    const int track = a.selectedTrack();
    int added;
    { auto g = a.project().lock(); added = chains::apply(a.project(), track, effects, replace); }
    a.notifyChanged(true);
    a.commit(name);
    QString said = added < int(effects.size()) ? QStringLiteral("Only %1 effects fit on this track.").arg(added) : QString();
    if (!missing.isEmpty()) said += QStringLiteral(" Not installed, or turned off: %1.").arg(missing.join(QStringLiteral(", ")));
    if (!said.isEmpty()) emit a.statusMessage(said.trimmed());
}

// The settings of an effect as they were made: while the song plays, automation, LFOs and macros
// move them on top of that. The project is locked by the caller
static std::vector<float> restingParams(const Project& p, int trackId, const EffectSlot& e) {
    std::vector<float> out = e.params;
    const QString prefix = QStringLiteral("fx/%1/%2/").arg(trackId).arg(e.uid);
    for (const auto& a : p.automated)
        if (const int i = a.param.startsWith(prefix) ? a.param.mid(prefix.size()).toInt() : -1; i >= 0 && i < int(out.size()) && out[size_t(i)] == a.last) out[size_t(i)] = a.resting;
    return out;
}

void MixerController::showChainMenu() {
    auto& a = App::get();
    a.engine().storePluginStates();
    std::vector<EffectSlot> own;
    {
        auto g = a.project().lock();
        if (const Track* t = a.project().track(a.selectedTrack())) own = t->effects;
        for (EffectSlot& e : own) e.params = restingParams(a.project(), a.selectedTrack(), e);
    }
    QMenu menu;
    QMap<QString, QMenu*> types;
    const auto all = chains::list();
    for (const auto& c : all) {
        QMenu*& sub = types[c.type];
        if (!sub) sub = menu.addMenu(menuText(c.type));
        QMenu* target = own.empty() ? sub : sub->addMenu(menuText(c.name));
        const auto use = [c](bool replace) {
            QStringList missing;
            const auto effects = chains::load(c, &missing);
            applyChain(QStringLiteral("Chain “%1”").arg(c.name), effects, missing, replace);
        };
        if (own.empty()) target->addAction(menuText(c.name), [use] { use(true); });
        else {
            target->addAction(QStringLiteral("Replace the effects"), [use] { use(true); });
            target->addAction(QStringLiteral("Add after them"), [use] { use(false); });
        }
        if (!c.factory && !own.empty()) {
            target->addSeparator();
            target->addAction(QStringLiteral("Delete this chain"), [c] {
                if (QMessageBox::question(nullptr, QStringLiteral("Delete the chain"), QStringLiteral("Move “%1” to the recycle bin?").arg(c.name)) == QMessageBox::Yes) chains::remove(c);
            });
        }
    }
    menu.addSeparator();
    menu.addAction(QStringLiteral("Save this chain…"), [own] {
        bool ok = false;
        const QString name = QInputDialog::getText(nullptr, QStringLiteral("Save the chain"), QStringLiteral("Name:"), QLineEdit::Normal, {}, &ok).trimmed();
        if (!ok || name.isEmpty()) return;
        if (chains::exists(name) && QMessageBox::question(nullptr, QStringLiteral("Save the chain"), QStringLiteral("“%1” exists already. Replace it?").arg(name)) != QMessageBox::Yes) return;
        QString error;
        if (chains::save(name, own, &error)) emit App::get().statusMessage(QStringLiteral("Chain “%1” saved: find it in this menu, on any track.").arg(name));
        else QMessageBox::warning(nullptr, QStringLiteral("Save the chain"), error);
    })->setEnabled(!own.empty());
    menu.addAction(QStringLiteral("Copy the effects"), [own] { s_copiedChain = chains::toJson(own); })->setEnabled(!own.empty());
    menu.addAction(QStringLiteral("Paste the effects"), [] {
        QStringList missing;
        const auto effects = chains::fromJson(s_copiedChain, &missing);
        applyChain(QStringLiteral("Paste effects"), effects, missing, false);
    })->setEnabled(!s_copiedChain.isEmpty());
    menu.exec(QCursor::pos());
}

void MixerController::moveEffect(int uid, int delta) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Track* tr = a.project().track(a.selectedTrack());
        if (!tr) return;
        auto& v = tr->effects;
        auto it = std::find_if(v.begin(), v.end(), [uid](const EffectSlot& e) { return e.uid == uid; });
        if (it == v.end()) return;
        const int i = int(it - v.begin()), j = i + delta;
        if (j < 0 || j >= int(v.size())) return;
        std::swap(v[size_t(i)], v[size_t(j)]);
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Move effect"));
}

void MixerController::placeEffect(int uid, int before) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Track* tr = a.project().track(a.selectedTrack());
        if (!tr) return;
        auto& v = tr->effects;
        const auto it = std::find_if(v.begin(), v.end(), [uid](const EffectSlot& e) { return e.uid == uid; });
        if (it == v.end()) return;
        const int from = int(it - v.begin()), to = std::clamp(before, 0, int(v.size()));
        if (to == from || to == from + 1) return;
        if (to < from) std::rotate(v.begin() + to, it, it + 1);
        else std::rotate(it, it + 1, v.begin() + to);
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Move effect"));
}

void MixerController::showEffectMenu(int uid) {
    setCurrentEffect(uid);
    auto& a = App::get();
    int at = -1, count = 0;
    bool vst = false;
    {
        auto g = a.project().lock();
        const Track* t = a.project().track(a.selectedTrack());
        if (!t) return;
        count = int(t->effects.size());
        for (int i = 0; i < count; ++i) if (t->effects[size_t(i)].uid == uid) { at = i; vst = t->effects[size_t(i)].type == EffectType::Vst3; }
    }
    if (at < 0) return;
    QMenu m;
    m.addAction(QStringLiteral("Copy"), [this, uid] { copyEffect(uid); });
    m.addAction(m_copied.uid ? QStringLiteral("Paste %1 after").arg(titleOf(m_copied)) : QStringLiteral("Paste"), [this, uid] { pasteEffect(uid); })->setEnabled(m_copied.uid != 0);
    m.addAction(QStringLiteral("Duplicate"), [this, uid] {
        const EffectSlot kept = m_copied;
        copyEffect(uid);
        insertEffect(m_copied, uid, QStringLiteral("Duplicate effect"), QStringLiteral("fx/%1/%2/").arg(App::get().selectedTrack()).arg(uid));
        m_copied = kept;
    });
    m.addSeparator();
    m.addAction(QStringLiteral("Move up"), [this, uid] { moveEffect(uid, -1); })->setEnabled(at > 0);
    m.addAction(QStringLiteral("Move down"), [this, uid] { moveEffect(uid, 1); })->setEnabled(at + 1 < count);
    m.addSeparator();
    if (!vst) m.addAction(QStringLiteral("Reset settings"), [this, uid] { resetEffect(uid); });
    m.addAction(QStringLiteral("Remove"), [this, uid] { removeEffect(uid); });
    m.exec(QCursor::pos());
}

void MixerController::copyEffect(int uid) {
    auto& a = App::get();
    auto g = a.project().lock();
    const EffectSlot* e = a.project().effect(a.selectedTrack(), uid);
    if (!e) return;
    m_copied = *e;
    m_copied.params = restingParams(a.project(), a.selectedTrack(), *e);
    if (e->type == EffectType::Vst3) if (auto* plugin = a.engine().effectPlugin(uid)) m_copied.pluginState = plugin->saveState();
}

void MixerController::pasteEffect(int after) {
    if (m_copied.uid) insertEffect(m_copied, after, QStringLiteral("Paste effect"));
}

void MixerController::insertEffect(EffectSlot e, int after, const QString& label, const QString& linksOf) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Track* tr = a.project().track(a.selectedTrack());
        if (!tr) return;
        auto& v = tr->effects;
        if (v.size() >= MAX_EFFECTS_PER_TRACK) {
            emit a.statusMessage(QStringLiteral("“%1” already has %2 effects.").arg(tr->name).arg(MAX_EFFECTS_PER_TRACK));
            return;
        }
        e.uid = a.project().newId();
        auto it = std::find_if(v.begin(), v.end(), [after](const EffectSlot& x) { return x.uid == after; });
        v.insert(it == v.end() ? it : it + 1, e);
        if (!linksOf.isEmpty()) modulation::copyLinks(a.project(), linksOf, QStringLiteral("fx/%1/%2/").arg(tr->id).arg(e.uid));
        ++a.project().structureVersion;
    }
    m_current = e.uid;
    a.notifyChanged(true);
    a.commit(label);
}

void MixerController::resetEffect(int uid) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        EffectSlot* e = a.project().effect(a.selectedTrack(), uid);
        if (!e || e->type == EffectType::Vst3) return;
        const auto& infos = effectParams(e->type);
        if (infos.empty()) return;      // its plugin is off: the settings are kept
        e->params = defaultValues(infos);
    }
    a.commit(QStringLiteral("Reset effect"));
    emit a.projectChanged();
}

void MixerController::compareEffect(int uid) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        EffectSlot* e = a.project().effect(a.selectedTrack(), uid);
        if (!e || e->type == EffectType::Vst3) return;
        e->params = restingParams(a.project(), a.selectedTrack(), *e);
        if (e->other.empty()) e->other = e->params;
        else std::swap(e->params, e->other);
        // The track that drives it is not a part of the comparison (and tracks may have moved since)
        if (const int side = sidechainParam(e->type); side >= 0 && size_t(side) < std::min(e->params.size(), e->other.size())) e->params[size_t(side)] = e->other[size_t(side)];
        e->onB = !e->onB;
    }
    a.commit(QStringLiteral("Compare settings"));
    emit a.projectChanged();
}

QVariantList MixerController::otherTracks() const {
    auto& a = App::get();
    QVariantList out { QVariantMap { { "id", 0 }, { "name", QStringLiteral("Compare with…") } } };
    auto g = a.project().lock();
    for (const Track& t : a.project().tracks) if (t.id != a.selectedTrack()) out << QVariantMap { { "id", t.id }, { "name", QStringLiteral("Against ") + t.name } };
    return out;
}

void MixerController::sameLoudness(int uid) {
    auto& a = App::get();
    bool set = false;
    float louder = 0;
    {
        auto g = a.project().lock();
        EffectSlot* e = a.project().effect(a.selectedTrack(), uid);
        if (!e) return;
        if (e->trim != 0.f) e->trim = 0;
        else {
            set = true;
            if (e->bypass || !a.engine().effectLoudness(uid, &louder)) louder = 1000;
            else {
                e->trim = std::clamp(-std::round(louder * 10) / 10, -36.f, 36.f);
                if (e->trim == 0.f) louder = 500;
            }
        }
    }
    if (set && louder > 900) { emit a.statusMessage(QStringLiteral("Play the song for a moment, with this effect on: it has to be heard first.")); return; }
    if (set && louder > 400) { emit a.statusMessage(QStringLiteral("This effect is already as loud as the sound without it.")); return; }
    a.commit(set ? QStringLiteral("Same loudness") : QStringLiteral("Loudness as it comes"));
    emit a.projectChanged();
}

void MixerController::setBare(bool on) {
    auto& a = App::get();
    if (on == m_bareOn) return;
    float louder = 0;
    if (on) {
        auto g = a.project().lock();
        if (!a.engine().chainLoudness(&louder)) { louder = 0; emit a.statusMessage(QStringLiteral("Not heard yet: play the song with the effects first, and the bare sound will be as loud.")); }
    }
    a.engine().playBare(on ? a.selectedTrack() : -1, louder);
    m_bareOn = on;
    emit changed();
}

void MixerController::removeEffect(int uid) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Track* tr = a.project().track(a.selectedTrack());
        if (!tr) return;
        auto& v = tr->effects;
        v.erase(std::remove_if(v.begin(), v.end(), [uid](const EffectSlot& e) { return e.uid == uid; }), v.end());
        a.project().pruneLinks();
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Remove effect"));
}

void MixerController::setEffectEnabled(int uid, bool on) {
    auto& a = App::get();
    { auto g = a.project().lock(); if (EffectSlot* e = a.project().effect(a.selectedTrack(), uid)) e->bypass = !on; }
    a.commit(on ? QStringLiteral("Enable effect") : QStringLiteral("Bypass effect"));
}

void MixerController::setEffectPart(int uid, int part) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        EffectSlot* e = a.project().effect(a.selectedTrack(), uid);
        if (!e || int(e->part) == part) return;
        e->part = EffectPart(std::clamp(part, 0, int(EffectPart::High)));
    }
    a.commit(QStringLiteral("Part of the sound"));
    emit a.projectChanged();
}

void MixerController::openPluginEditor(int uid) {
    if (auto* p = App::get().engine().effectPlugin(uid)) p->showEditor();
    else QMessageBox::warning(nullptr, QStringLiteral("Plugin"), QStringLiteral("The plugin could not be loaded."));
}

void MixerController::chooseEffectSound(int uid) {
    auto& a = App::get();
    QString before, title;
    { auto g = a.project().lock(); if (const EffectSlot* e = a.project().effect(a.selectedTrack(), uid)) { before = e->file; title = soundOf(*e).value("title").toString(); } }
    const QString f = QFileDialog::getOpenFileName(nullptr, title, before.isEmpty() ? QString() : QFileInfo(before).absolutePath(), QStringLiteral("Audio (*.wav *.mp3 *.flac *.ogg *.aif *.aiff)"));
    if (!f.isEmpty()) setEffectSound(uid, f);
}

void MixerController::setEffectSound(int uid, const QString& given) {
    const QString file = given.startsWith(QStringLiteral("file:")) ? QUrl(given).toLocalFile() : given;
    auto& a = App::get();
    if (!file.isEmpty() && !SampleCache::instance().get(file)) { QMessageBox::warning(nullptr, QStringLiteral("Sound"), QStringLiteral("This file cannot be read as a sound.")); return; }
    {
        auto g = a.project().lock();
        EffectSlot* e = a.project().effect(a.selectedTrack(), uid);
        const auto* plugin = e ? PluginManager::instance().provider(nativeProvides(e->type)) : nullptr;
        if (!plugin || plugin->file.isEmpty()) return;
        e->file = file;
        // The setting that listens to it
        const auto& infos = effectParams(e->type);
        for (size_t i = 0; i < infos.size() && i < e->params.size(); ++i)
            if (infos[i].name == plugin->file.value("Param").toString())
                if (const auto at = infos[i].choices.indexOf(plugin->file.value("Choice").toString()); at >= 0 && !file.isEmpty()) e->params[i] = float(at);
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Sound of an effect"));
}

void MixerController::setOutput(int index) {
    const int id = m_outputs.value(index).toMap().value("id").toInt();
    auto& a = App::get();
    { auto g = a.project().lock(); if (Track* t = a.project().track(a.selectedTrack())) t->output = id; }
    a.commit(QStringLiteral("Route track"));
}

void MixerController::addSend(int busId) {
    auto& a = App::get();
    { auto g = a.project().lock(); if (Track* t = a.project().track(a.selectedTrack())) t->sends.push_back({ busId, 0.4f }); }
    a.notifyChanged(false);
    a.commit(QStringLiteral("Add send"));
}

void MixerController::removeSend(int busId) {
    auto& a = App::get();
    { auto g = a.project().lock(); a.project().removeSend(a.selectedTrack(), busId); }
    a.notifyChanged(false);
    a.commit(QStringLiteral("Remove send"));
}

void MixerController::setSendBeforeFader(int busId, bool on) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        if (Track* t = a.project().track(a.selectedTrack())) for (Send& s : t->sends) if (s.target == busId) s.pre = on;
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(on ? QStringLiteral("Send before the fader") : QStringLiteral("Send after the fader"));
}

void MixerController::setDelay(double ms, bool done) {
    auto& a = App::get();
    bool first = false;     // the engine then has to keep the last moments of the tracks
    {
        auto g = a.project().lock();
        Track* t = a.project().track(a.selectedTrack());
        if (!t || a.selectedTrack() == MASTER_ID) return;
        first = t->delay == 0.f;
        t->delay = std::clamp(float(ms), -Track::MAX_DELAY, Track::MAX_DELAY);
        if (first) ++a.project().structureVersion;
    }
    a.notifyChanged(first);
    if (done) a.commit(QStringLiteral("Delay of a track"));
}

} // namespace halfstar

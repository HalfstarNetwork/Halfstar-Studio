#include "PluginSettings.h"
#include "Controllers.h"
#include "core/App.h"
#include "core/PluginOutputs.h"

#include <QCursor>
#include <QMenu>

#include <algorithm>

namespace halfstar {

PluginSettings::PluginSettings(QObject* parent) : QObject(parent) {
    connect(&App::get(), &App::projectChanged, this, &PluginSettings::rebuild);
    connect(&App::get().engine(), &AudioEngine::pluginEdited, this, [this](const QString& param, bool known, bool) {
        if (known || m_prefix.isEmpty() || !param.startsWith(m_prefix)) return;
        const QString id = param.mid(m_prefix.size());
        if (id.isEmpty() && readPrograms()) emit changed();     // another program, chosen in its window
        if (id.isEmpty() || id == m_last) return;
        for (const auto& v : find({}))
            if (v.toMap().value("id").toString() == id) { m_last = id; m_lastName = v.toMap().value("name").toString(); emit changed(); }
    });
}

void PluginSettings::setPrefix(const QString& p) {
    if (p == m_prefix) return;
    m_prefix = p;
    m_last.clear();
    m_lastName.clear();
    m_knobs = ParamBridge::knobsOf(m_prefix);
    readPrograms();
    emit changed();
}

void PluginSettings::rebuild() {
    const QVariantList knobs = ParamBridge::knobsOf(m_prefix);
    if (!readPrograms() && knobs == m_knobs) return;
    m_knobs = knobs;
    emit changed();
}

bool PluginSettings::readPrograms() {
    PluginInstance* plugin = m_prefix.isEmpty() ? nullptr : App::get().engine().pluginOf(m_prefix);
    const QStringList names = plugin ? plugin->programs() : QStringList();
    const int now = names.isEmpty() ? -1 : plugin->program();
    const int others = plugin && m_prefix.startsWith(QLatin1String("tr/")) ? int(plugin->outputs().size()) : 0;
    if (names == m_programs && now == m_program && others == m_outputs) return false;
    m_outputs = others;
    m_programs = names;
    m_program = now;
    return true;
}

void PluginSettings::setProgram(int index) {
    PluginInstance* plugin = m_prefix.isEmpty() ? nullptr : App::get().engine().pluginOf(m_prefix);
    if (!plugin || index < 0 || index >= m_programs.size()) return;
    plugin->setProgram(index);
    readPrograms();
    emit changed();
}

QVariantList PluginSettings::find(const QString& text) const {
    auto& a = App::get();
    PluginInstance* plugin = m_prefix.isEmpty() ? nullptr : a.engine().pluginOf(m_prefix);
    if (!plugin) return {};
    const auto all = plugin->parameters();
    auto g = a.project().lock();
    const auto* known = a.project().pluginParams(m_prefix);
    QVariantList out;
    for (const auto& p : all) {
        if (!p.name.contains(text, Qt::CaseInsensitive)) continue;
        if (known && std::any_of(known->begin(), known->end(), [&](const PluginParam& k) { return k.id == p.id; })) continue;
        out << QVariantMap { { "id", QString::number(p.id) }, { "name", p.name } };
    }
    return out;
}

void PluginSettings::add(const QString& id) {
    auto& a = App::get();
    PluginInstance* plugin = m_prefix.isEmpty() ? nullptr : a.engine().pluginOf(m_prefix);
    if (!plugin) return;
    const auto all = plugin->parameters();
    const auto it = std::find_if(all.begin(), all.end(), [&](const PluginParam& p) { return QString::number(p.id) == id; });
    if (it == all.end()) return;
    {
        auto g = a.project().lock();
        auto* known = a.project().pluginParams(m_prefix);
        if (!known || std::any_of(known->begin(), known->end(), [&](const PluginParam& k) { return k.id == it->id; })) return;
        known->push_back(*it);
    }
    if (id == m_last) { m_last.clear(); m_lastName.clear(); }
    a.commit(QStringLiteral("Add knob %1").arg(it->name));
    emit a.projectChanged();
    emit changed();
}

void PluginSettings::showOutputs() {
    auto& a = App::get();
    PluginInstance* plugin = m_prefix.isEmpty() ? nullptr : a.engine().pluginOf(m_prefix);
    if (!plugin) return;
    const int track = m_prefix.section(QLatin1Char('/'), 1, 1).toInt();
    const QStringList names = plugin->outputs();
    QStringList missing;
    QMenu menu;
    for (int i = 0; i < names.size(); ++i) {
        int bus;
        { auto g = a.project().lock(); bus = outputs::find(a.project(), track, i + 1); }
        if (!bus) missing << names[i];
        QAction* one = menu.addAction(names[i]);
        one->setCheckable(true);
        one->setChecked(bus != 0);
        connect(one, &QAction::triggered, this, [this, track, pair = i + 1, bus, name = names[i]] { if (bus) removeOutput(bus, name); else addOutputs(track, { { pair, name } }); });
    }
    if (missing.size() > 1) {
        menu.addSeparator();
        connect(menu.addAction(QStringLiteral("All of them")), &QAction::triggered, this, [this, track, names] {
            std::vector<std::pair<int, QString>> all;
            for (int i = 0; i < names.size(); ++i) all.push_back({ i + 1, names[i] });
            addOutputs(track, all);
        });
    }
    menu.exec(QCursor::pos());
}

void PluginSettings::addOutputs(int track, const std::vector<std::pair<int, QString>>& wanted) {
    auto& a = App::get();
    int made = 0;
    {
        auto g = a.project().lock();
        for (const auto& [pair, name] : wanted)
            if (!outputs::find(a.project(), track, pair) && outputs::add(a.project(), track, pair, name)) ++made;
    }
    if (!made) return;
    a.notifyChanged(true);
    a.commit(made == 1 ? QStringLiteral("Track for an output") : QStringLiteral("Tracks for the outputs"));
    emit a.statusMessage(QStringLiteral("Choose in the window of the plugin which of its sounds go there."));
}

void PluginSettings::removeOutput(int bus, const QString& name) {
    auto& a = App::get();
    { auto g = a.project().lock(); a.project().removeTrack(bus); }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Remove the track of %1").arg(name));
}

void PluginSettings::addLastMoved() { add(m_last); }

void PluginSettings::automateLastMoved() {
    const QString id = m_last;
    if (id.isEmpty()) return;
    add(id);
    App::get().createAutomation(m_prefix + id);
}

} // namespace halfstar

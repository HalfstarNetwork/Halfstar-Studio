#include "PluginSettings.h"
#include "Controllers.h"
#include "core/App.h"

#include <algorithm>

namespace halfstar {

PluginSettings::PluginSettings(QObject* parent) : QObject(parent) {
    connect(&App::get(), &App::projectChanged, this, &PluginSettings::rebuild);
    connect(&App::get().engine(), &AudioEngine::pluginEdited, this, [this](const QString& param, bool known, bool) {
        if (known || m_prefix.isEmpty() || !param.startsWith(m_prefix)) return;
        const QString id = param.mid(m_prefix.size());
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
    emit changed();
}

void PluginSettings::rebuild() {
    const QVariantList knobs = ParamBridge::knobsOf(m_prefix);
    if (knobs == m_knobs) return;
    m_knobs = knobs;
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

void PluginSettings::addLastMoved() { add(m_last); }

} // namespace halfstar

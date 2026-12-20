#include "Extensions.h"
#include "PluginManager.h"

#include <QSettings>
#include <map>

namespace halfstar {

Extensions& Extensions::get() {
    static Extensions e;
    return e;
}

const AudioEncoder* Extensions::encoder(const QString& id) const {
    for (const auto& e : encoders) if (e.id == id) return &e;
    return nullptr;
}

const ProjectTemplate* Extensions::projectTemplate(const QString& id) const {
    for (const auto& t : templates) if (t.id == id) return &t;
    return nullptr;
}

void buildFromTemplate(Project& p, const QString& templateId) {
    const auto* t = Extensions::get().projectTemplate(templateId);
    if (t && t->build) t->build(p);
    else p.clear();
}

QString defaultTemplateId() {
    return QSettings().value("project/defaultTemplate", QStringLiteral("halfstar.basic")).toString();
}

namespace modules {

struct Entry { QString name; Factory factory; std::unique_ptr<Module> instance; };

static std::vector<Entry>& registry() {
    static std::vector<Entry> r;
    return r;
}

bool registerModule(const char* pluginName, Factory factory) {
    registry().push_back({ QString::fromUtf8(pluginName), std::move(factory), nullptr });
    return true;
}

void startupAll() {
    auto& pm = PluginManager::instance();
    for (auto& e : registry()) {
        if (e.instance) continue;
        // A module without a descriptor (unusual build) is started anyway
        const auto* d = pm.find(e.name);
        if (d && !d->enabled) continue;
        e.instance = e.factory();
        e.instance->startup();
    }
}

void shutdownAll() {
    for (auto it = registry().rbegin(); it != registry().rend(); ++it)
        if (it->instance) { it->instance->shutdown(); it->instance.reset(); }
}

QStringList started() {
    QStringList l;
    for (auto& e : registry()) if (e.instance) l << e.name;
    return l;
}

} // namespace modules

} // namespace halfstar

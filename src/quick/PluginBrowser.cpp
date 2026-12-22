#include "PluginBrowser.h"
#include "core/App.h"
#include "core/PluginManager.h"
#include "core/Params.h"
#include "core/Presets.h"
#include "ui/PluginLook.h"
#include "ui/TrackActions.h"
#include "vst/PluginScanner.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QSettings>
#include <algorithm>

namespace halfstar {

PluginBrowser::PluginBrowser(QObject* parent) : QObject(parent) {
    m_favorites = QSettings().value("browser/favoritePlugins").toStringList();
    const QString last = QSettings().value("browser/pluginKind", m_kind).toString();
    if (last != QStringLiteral("installed")) m_kind = last;
    addOwn();
    addInstalled();
    rebuild();
    auto* scanner = &PluginScanner::instance();
    connect(scanner, &PluginScanner::changed, this, [this] { addInstalled(); rebuild(); });
    connect(scanner, &PluginScanner::progress, this, &PluginBrowser::progress);
}

void PluginBrowser::addOwn() {
    for (const auto& d : PluginManager::instance().plugins()) {
        if (d.type != QStringLiteral("VST3") || !d.enabled) continue;
        Entry e;
        e.own = true;
        e.id = d.name;
        e.name = d.friendlyName;
        if (e.name.startsWith(QStringLiteral("Halfstar "))) e.name = e.name.mid(9);
        e.vendor = QStringLiteral("Halfstar");
        e.description = d.description;
        for (const QString& p : d.provides) {
            if (p.startsWith(QStringLiteral("instrument:"))) { e.instrument = true; e.item = QStringLiteral("native:") + p.mid(11); }
            else if (p.startsWith(QStringLiteral("effect:"))) e.item = p;
        }
        if (e.item.isEmpty()) continue;
        if (!e.instrument) {
            const auto& families = effectFamilies();
            const bool known = std::any_of(families.begin(), families.end(), [&](const EffectFamily& f) { return f.name == d.menuGroup; });
            e.family = known ? d.menuGroup : QStringLiteral("Other");
        }
        const PluginLook look = PluginLook::of(d);
        e.icon = look.icon;
        e.color = look.color;
        m_entries << e;
    }
    // The built-in sampler is not a plugin file, but it is an instrument like the others
    Entry s;
    s.own = s.instrument = true;
    s.id = QStringLiteral("Sampler");
    s.name = QStringLiteral("Sampler");
    s.vendor = QStringLiteral("Halfstar");
    s.description = QStringLiteral("Plays one of your sounds on the keyboard, or cut into slices. Drop a sound on its track.");
    s.item = QStringLiteral("native:Sampler");
    s.icon = QStringLiteral("wave");
    s.color = QStringLiteral("#4a90d0");
    m_entries.prepend(s);
    s.id = s.name = QStringLiteral("Drum pads");
    s.description = QStringLiteral("Sixteen sounds on one track, to play with the keyboard or a pad controller. Comes with kits; drop your sounds on the pads.");
    s.item = QStringLiteral("native:Drum pads");
    s.icon = QStringLiteral("grid");
    s.color = QStringLiteral("#d9822b");
    m_entries.insert(1, s);
    s.id = s.name = QStringLiteral("SoundFont");
    s.description = QStringLiteral("Plays SoundFont (.sf2) and SFZ files: thousands of free instruments, from pianos to orchestras.");
    s.item = QStringLiteral("native:SoundFont");
    s.icon = QStringLiteral("piano");
    s.color = QStringLiteral("#3f9e8f");
    m_entries.insert(2, s);
}

bool PluginBrowser::matchesKind(const Entry& e, const QString& kind) const {
    if (kind == QStringLiteral("instruments")) return e.instrument;
    if (kind == QStringLiteral("effects")) return !e.instrument;
    if (kind == QStringLiteral("installed")) return !e.own;
    if (kind == QStringLiteral("favorites")) return m_favorites.contains(e.id);
    return true;
}

bool PluginBrowser::matchesSearch(const Entry& e) const {
    const QString text = QStringList { e.name, e.vendor, e.family, e.description, e.instrument ? QStringLiteral("instrument") : QStringLiteral("effect") }.join(QLatin1Char(' '));
    for (const QString& word : m_search.split(QLatin1Char(' '), Qt::SkipEmptyParts)) if (!text.contains(word, Qt::CaseInsensitive)) return false;
    return true;
}

QVariantList PluginBrowser::kinds() const {
    QVariantList out;
    auto add = [&](const char* key, const char* name, bool always) {
        const int n = int(std::count_if(m_entries.begin(), m_entries.end(), [&](const Entry& e) { return matchesKind(e, QString::fromLatin1(key)) && matchesSearch(e); }));
        if (always || n > 0 || m_kind == QLatin1String(key)) out << QVariantMap { { "key", QString::fromLatin1(key) }, { "name", QString::fromUtf8(name) }, { "count", n } };
    };
    add("all", "All", true);
    add("instruments", "Instruments", true);
    add("effects", "Effects", true);
    add("favorites", "★", false);
    add("installed", "Installed", false);
    return out;
}

QVariantList PluginBrowser::families() const {
    QVariantList out;
    for (const EffectFamily& f : effectFamilies())
        if (std::any_of(m_entries.begin(), m_entries.end(), [&](const Entry& e) { return e.family == f.name; }))
            out << QVariantMap { { "key", f.name }, { "name", f.name.section(QLatin1Char(' '), 0, 0) },
                                 { "icon", f.icon }, { "color", f.color } };
    return out;
}

void PluginBrowser::rebuild() {
    m_sections.clear();
    auto section = [&](const QString& title, auto keep) {
        QVariantList items;
        for (const Entry& e : m_entries) {
            if (!keep(e) || !matchesKind(e, m_kind) || !matchesSearch(e)) continue;
            if (m_kind == QStringLiteral("effects") && !m_family.isEmpty() && e.family != m_family) continue;
            items << QVariantMap { { "id", e.id }, { "name", e.name }, { "detail", e.own ? (e.instrument ? QStringLiteral("Instrument") : e.family.section(QLatin1Char(' '), 0, 0)) : e.vendor },
                                   { "description", e.description }, { "instrument", e.instrument }, { "own", e.own }, { "item", e.item },
                                   { "icon", e.icon }, { "color", e.color }, { "favorite", m_favorites.contains(e.id) } };
        }
        if (!items.isEmpty()) m_sections << QVariantMap { { "title", title }, { "items", items } };
    };
    section(QStringLiteral("Instruments"), [](const Entry& e) { return e.own && e.instrument; });
    for (const EffectFamily& f : effectFamilies()) section(f.name, [&](const Entry& e) { return e.own && e.family == f.name; });
    section(QStringLiteral("Other effects"), [](const Entry& e) { return e.own && e.family == QStringLiteral("Other"); });
    section(QStringLiteral("Installed instruments"), [](const Entry& e) { return !e.own && e.instrument; });
    section(QStringLiteral("Installed effects"), [](const Entry& e) { return !e.own && !e.instrument; });
    emit changed();
}

void PluginBrowser::setKind(const QString& k) {
    if (k == m_kind) return;
    m_kind = k;
    m_family.clear();
    QSettings().setValue("browser/pluginKind", k);
    rebuild();
}
void PluginBrowser::setFamily(const QString& f) { if (f != m_family) { m_family = f; rebuild(); } }
void PluginBrowser::setSearch(const QString& s) { if (s != m_search) { m_search = s; rebuild(); } }

QString PluginBrowser::folders() const {
    return PluginHost::available() ? PluginHost::searchPaths().join(QLatin1Char('\n')) : QStringLiteral("This build cannot load plugins.");
}

bool PluginBrowser::scanning() const { return PluginScanner::instance().running(); }
QString PluginBrowser::scanText() const {
    const auto& scanner = PluginScanner::instance();
    return scanner.left() ? QStringLiteral("%1 · %2 left").arg(scanner.current()).arg(scanner.left()) : QString();
}
QString PluginBrowser::problems() const {
    QStringList out;
    const auto all = PluginScanner::instance().problems();
    for (const auto& p : all.mid(0, 8)) out << QStringLiteral("%1: %2").arg(QFileInfo(p.file).completeBaseName(), p.why);
    if (all.size() > 8) out << QStringLiteral("and %1 more").arg(all.size() - 8);
    return out.join(QLatin1Char('\n'));
}

void PluginBrowser::ensureScanned() {
    if (m_scanned) return;
    m_scanned = true;
    PluginScanner::instance().refresh();
}
void PluginBrowser::scan() {
    m_scanned = true;
    PluginScanner::instance().refresh(true);
}

void PluginBrowser::addInstalled() {
    const auto found = PluginScanner::instance().list();
    const QString own = QDir(PluginManager::appPluginsDir()).absolutePath();
    m_entries.removeIf([](const Entry& e) { return !e.own; });
    for (const auto& d : found) {
        if (QDir(d.path).absolutePath().startsWith(own)) continue;
        Entry e;
        e.id = d.path + QLatin1Char('|') + d.name;
        e.name = d.name;
        e.vendor = d.format == QStringLiteral("VST3") ? d.vendor : d.vendor.isEmpty() ? d.format : d.format + QStringLiteral(" · ") + d.vendor;
        e.instrument = d.instrument;
        e.item = QStringLiteral("%1:%2|%3").arg(d.instrument ? QStringLiteral("vst3") : QStringLiteral("vst3fx"), d.path, d.name);
        e.icon = d.instrument ? QStringLiteral("piano") : QStringLiteral("plugin");
        e.color = PluginLook().color;
        m_entries << e;
    }
}

void PluginBrowser::addFolder() {
    const QString d = QFileDialog::getExistingDirectory(nullptr, QStringLiteral("Folder with VST3 or VST2 plugins"));
    if (d.isEmpty()) return;
    QStringList list = QSettings().value("vst3/folders").toStringList();
    if (!list.contains(d)) list << d;
    QSettings().setValue("vst3/folders", list);
    scan();
}

void PluginBrowser::add(const QString& item) {
    auto& a = App::get();
    if (isEffectItem(item)) addEffectToTrack(a.selectedTrack(), item);
    else dropOnTrack(0, item);
}

void PluginBrowser::listen(const QString& item) {
    if (!item.startsWith(QStringLiteral("native:")) || item == QStringLiteral("native:Sampler") || item == QStringLiteral("native:Drum pads") || item == QStringLiteral("native:SoundFont")) return;
    if (!QSettings().value("browser/preview", true).toBool()) return;
    const InstrumentType type = instrumentForFeature(QStringLiteral("instrument:") + item.mid(7));
    App::get().engine().previewInstrument(type, initialParams(type), type == InstrumentType::Bass808 ? 36 : 60);
}

void PluginBrowser::toggleFavorite(const QString& id) {
    if (!m_favorites.removeOne(id)) m_favorites << id;
    QSettings().setValue("browser/favoritePlugins", m_favorites);
    rebuild();
}

} // namespace halfstar

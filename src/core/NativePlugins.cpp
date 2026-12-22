#include "NativePlugins.h"
#include "PluginManager.h"
#include "audio/Sample.h"

#include <QDir>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibrary>
#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>

namespace halfstar::native {

namespace {

struct Entry {
    QString feature;
    std::once_flag loaded;
    std::vector<ParamInfo> params;
};

// Entries never move or go away: the audio thread reads them without a lock
constexpr int kMaxEntries = 512;
std::array<std::unique_ptr<Entry>, kMaxEntries> s_entries;
std::atomic<int> s_count { 0 };
std::mutex s_mutex;

Entry* entry(int type) {
    const int i = type - NATIVE_TYPE_BASE;
    return i >= 0 && i < s_count.load(std::memory_order_acquire) ? s_entries[size_t(i)].get() : nullptr;
}

// The module file inside a VST3 bundle (Contents/<architecture>/<name>.so, .vst3 or no suffix)
QString moduleFile(const QString& bundle) {
#if defined(Q_OS_WIN)
    const QString arch = QStringLiteral("x86_64-win");
#elif defined(Q_OS_MACOS)
    const QString arch = QStringLiteral("MacOS");
#else
    const QString arch = QStringLiteral("*-linux");
#endif
    const QDir contents(bundle + QStringLiteral("/Contents"));
    for (const QString& d : contents.entryList({ arch }, QDir::Dirs | QDir::NoDotAndDotDot))
        for (const QFileInfo& f : QDir(contents.filePath(d)).entryInfoList(QDir::Files))
            if (f.suffix() == QStringLiteral("so") || f.suffix() == QStringLiteral("vst3") || f.suffix().isEmpty()) return f.absoluteFilePath();
    return {};
}

std::vector<ParamInfo> describe(const QString& feature) {
    std::vector<ParamInfo> out;
    const QString file = moduleFile(PluginManager::instance().nativeBundle(feature));
    if (file.isEmpty()) return out;
    QLibrary lib(file); // stays loaded: the host opens the same module when the plugin is used
    using Describe = const char* (*)();
    const auto fn = reinterpret_cast<Describe>(lib.resolve("halfstarPluginDescription"));
    if (!fn) return out;
    for (const QJsonValue v : QJsonDocument::fromJson(QByteArray(fn())).object().value("params").toArray()) {
        const QJsonObject o = v.toObject();
        ParamInfo p;
        p.name = o["name"].toString();
        p.min = float(o["min"].toDouble());
        p.max = float(o["max"].toDouble(1));
        p.def = float(o["default"].toDouble());
        p.kind = ParamKind(std::clamp(o["kind"].toInt(), 0, int(ParamKind::Choice)));
        p.unit = o["unit"].toString();
        p.group = o["group"].toString();
        for (const QJsonValue c : o["choices"].toArray()) p.choices << c.toString();
        out.push_back(p);
    }
    return out;
}

} // namespace

int typeFor(const QString& feature) {
    std::lock_guard g(s_mutex);
    const int n = s_count.load();
    for (int i = 0; i < n; ++i) if (s_entries[size_t(i)]->feature == feature) return NATIVE_TYPE_BASE + i;
    if (n >= kMaxEntries) return NATIVE_TYPE_BASE;
    s_entries[size_t(n)] = std::make_unique<Entry>();
    s_entries[size_t(n)]->feature = feature;
    s_count.store(n + 1, std::memory_order_release);
    return NATIVE_TYPE_BASE + n;
}

QString feature(int type) {
    const Entry* e = entry(type);
    return e ? e->feature : QString();
}

QString name(int type) { return feature(type).section(QLatin1Char(':'), 1); }

const std::vector<ParamInfo>& params(int type) {
    static const std::vector<ParamInfo> none;
    Entry* e = entry(type);
    if (!e) return none;
    std::call_once(e->loaded, [e] { e->params = describe(e->feature); });
    return e->params;
}

bool picture(const QString& feature, int which, const std::vector<float>& params, std::vector<float>& out, const Sample* sound) {
    using Picture = int (*)(int, const float*, const float*, const float*, int, float, float*, int);
    static std::map<QString, Picture> known;
    auto it = known.find(feature);
    if (it == known.end()) {
        const QString file = moduleFile(PluginManager::instance().nativeBundle(feature));
        it = known.emplace(feature, file.isEmpty() ? nullptr : reinterpret_cast<Picture>(QLibrary(file).resolve("halfstarPluginPicture"))).first;
    }
    return it->second && it->second(which, params.data(), sound ? sound->left.data() : nullptr, sound ? sound->right.data() : nullptr, sound ? sound->frames() : 0, sound ? sound->sampleRate : 0.f, out.data(), int(out.size()));
}

QStringList features(const QString& prefix) {
    QStringList l;
    for (const auto& d : PluginManager::instance().plugins()) {
        if (!d.enabled || d.type != QStringLiteral("VST3")) continue;
        for (const QString& f : d.provides) if (f.startsWith(prefix) && !l.contains(f)) l << f;
    }
    return l;
}

} // namespace halfstar::native

#include "SessionAssets.h"
#include "audio/SoundBank.h"
#include "core/PluginManager.h"
#include "vst/PluginHost.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>

namespace halfstar::sessions {

static const QString kAsset = QStringLiteral("asset:"), kPlugin = QStringLiteral("vst3:"), kBank = QStringLiteral("bank:");

static QString plainName(const QString& s) {
    QString n = QFileInfo(QString(s).replace(QLatin1Char('\\'), QLatin1Char('/'))).fileName();
    n.replace(QRegularExpression(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1f]")), QStringLiteral("_"));
    while (n.startsWith(QLatin1Char('.'))) n.remove(0, 1);
    if (n.size() > 120) n = n.left(100) + n.right(20);
    return n;
}

bool SessionAssets::allowed(const QString& name) {
    static const QStringList exts { "wav", "mp3", "flac", "ogg", "aif", "aiff" };
    return exts.contains(QFileInfo(name).suffix().toLower());
}

bool SessionAssets::parse(const QString& ref, QString* hash, QString* name) {
    static const QRegularExpression re(QStringLiteral("^asset:([0-9a-f]{64})/(.+)$"));
    const auto m = re.match(ref);
    if (!m.hasMatch()) return false;
    *hash = m.captured(1);
    *name = plainName(m.captured(2));
    return allowed(*name);
}

QString SessionAssets::hashOf(const QString& path) {
    QFile f(path);
    QCryptographicHash h(QCryptographicHash::Sha256);
    if (!f.open(QIODevice::ReadOnly) || !h.addData(&f)) return {};
    return QString::fromLatin1(h.result().toHex());
}

QString SessionAssets::placeFor(const QString& hash, const QString& name) const { return m_folder + QLatin1Char('/') + hash.left(16) + QLatin1Char('/') + name; }

QString SessionAssets::soundRef(const QString& path) {
    if (path.isEmpty()) return {};
    // SoundFonts are too large to be sent: everybody uses their own copy, known by its name
    if (path.startsWith(kBank)) return path;
    if (soundbank::isBank(path)) { m_banks[plainName(path)] = path; return kBank + plainName(path); }
    if (const auto it = m_waiting.constFind(path); it != m_waiting.constEnd()) return *it;
    const QFileInfo f(path);
    if (!f.isFile() || !allowed(path)) return {};
    Known& k = m_hashes[path];
    const qint64 time = f.lastModified().toMSecsSinceEpoch();
    if (k.hash.isEmpty() || k.size != f.size() || k.time != time) k = { f.size(), time, hashOf(path) };
    if (k.hash.isEmpty()) return {};
    if (!m_files.contains(k.hash) || !QFileInfo::exists(m_files[k.hash])) m_files[k.hash] = path;
    return kAsset + k.hash + QLatin1Char('/') + plainName(path);
}

void SessionAssets::indexLibrary() {
    if (m_indexed) return;
    m_indexed = true;
    for (const auto& p : PluginManager::instance().plugins()) {
        if (p.dir.isEmpty()) continue;
        QDirIterator it(p.contentDir(QStringLiteral("Sounds")), QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) { const QString f = it.next(); m_library.insert(plainName(f), f); }
    }
}

QString SessionAssets::soundPath(const QString& ref, bool* missing) {
    if (missing) *missing = false;
    if (ref.startsWith(kBank)) return bankPath(plainName(ref.mid(kBank.size())));
    QString hash, name;
    if (!parse(ref, &hash, &name)) return {};
    if (const QString f = m_files.value(hash); !f.isEmpty() && QFileInfo::exists(f)) return f;
    // a sound of our packs, or received in an earlier session
    indexLibrary();
    QStringList places = m_library.values(name);
    places << placeFor(hash, name);
    for (const QString& f : std::as_const(places))
        if (QFileInfo::exists(f) && hashOf(f) == hash) { m_files[hash] = f; return f; }
    if (missing) *missing = true;
    const QString wait = placeFor(hash, name) + QStringLiteral(".waiting");
    m_waiting[wait] = kAsset + hash + QLatin1Char('/') + name;
    return wait;
}

// Next to the last SoundFont that was loaded. Not here: the name stays, so that it is not lost for the others
QString SessionAssets::bankPath(const QString& name) {
    if (!soundbank::isBank(name)) return {};
    if (const QString f = m_banks.value(name); !f.isEmpty() && QFileInfo::exists(f)) return f;
    if (const QString folder = QSettings().value(QStringLiteral("soundfont/folder")).toString(); !folder.isEmpty())
        if (const QString f = folder + QLatin1Char('/') + name; QFileInfo::exists(f)) return m_banks[name] = f;
    return kBank + name;
}

void SessionAssets::add(const QString& hash, const QString& path) { m_files[hash] = path; }

QString SessionAssets::pluginRef(const QString& path) const {
    const QString n = path.startsWith(kPlugin) ? path.mid(kPlugin.size()) : plainName(QDir::cleanPath(path));
    return n.isEmpty() ? QString() : kPlugin + n;
}

QString SessionAssets::pluginPath(const QString& ref) {
    if (!ref.startsWith(kPlugin)) return {};
    if (!m_scanned) {
        m_scanned = true;
        for (const QString& root : PluginHost::searchPaths()) {
            QDirIterator it(root, { QStringLiteral("*.vst3") }, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
            while (it.hasNext()) { const QString f = it.next(); if (!m_plugins.contains(plainName(f)) || f.size() < m_plugins[plainName(f)].size()) m_plugins[plainName(f)] = f; }
        }
    }
    const QString name = plainName(ref.mid(kPlugin.size()));
    return m_plugins.value(name, kPlugin + name);       // not installed here: the name stays, so it is not lost for the others
}

} // namespace halfstar::sessions

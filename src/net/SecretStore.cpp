#include "SecretStore.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

#ifdef _WIN32
#include <windows.h>
#include <dpapi.h>
#endif

namespace halfstar::SecretStore {

static QString path() { return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + QStringLiteral("/accounts.json"); }

static QJsonObject load() {
    QFile f(path());
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

static QByteArray protect(const QByteArray& plain, bool encrypt) {
#ifdef _WIN32
    DATA_BLOB in { DWORD(plain.size()), reinterpret_cast<BYTE*>(const_cast<char*>(plain.data())) }, out {};
    const BOOL ok = encrypt ? CryptProtectData(&in, L"Halfstar Studio", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)
                            : CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out);
    if (!ok) return {};
    const QByteArray result(reinterpret_cast<const char*>(out.pbData), int(out.cbData));
    LocalFree(out.pbData);
    return result;
#else
    Q_UNUSED(encrypt);
    return plain;
#endif
}

QString read(const QString& key) {
    const QByteArray data = QByteArray::fromBase64(load().value(key).toString().toLatin1());
    return data.isEmpty() ? QString() : QString::fromUtf8(protect(data, false));
}

void write(const QString& key, const QString& value) {
    QJsonObject o = load();
    if (value.isEmpty()) o.remove(key);
    else {
        const QByteArray data = protect(value.toUtf8(), true);
        if (data.isEmpty()) return;      // never stored in clear when encryption fails
        o[key] = QString::fromLatin1(data.toBase64());
    }
    QDir().mkpath(QFileInfo(path()).absolutePath());
    QSaveFile f(path());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Unbuffered)) return;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    const QByteArray content = QJsonDocument(o).toJson(QJsonDocument::Compact);
    if (f.write(content) == content.size()) f.commit();
}

} // namespace halfstar::SecretStore

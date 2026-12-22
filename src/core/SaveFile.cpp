#include "SaveFile.h"

#include <QSaveFile>

namespace halfstar {

bool saveFile(const QString& path, const QByteArray& content, QString* error) {
    QSaveFile f(path);
    // Without a buffer: QSaveFile does not notice when what is left in it cannot be written
    if (f.open(QIODevice::WriteOnly | QIODevice::Unbuffered)) {
        qint64 done = 0;
        while (done < content.size()) {
            // A disk that is nearly full takes a part of it, then says so at the next one
            const qint64 n = f.write(content.constData() + done, content.size() - done);
            if (n <= 0) break;
            done += n;
        }
        if (done == content.size() && f.commit()) return true;
    }
    if (error) *error = f.error() == QFileDevice::NoError ? QStringLiteral("The disk is full.") : f.errorString();
    return false;
}

} // namespace halfstar

#include "SongPreview.h"

#include "core/App.h"
#include "core/Extensions.h"

#include <QCoreApplication>

#include <memory>

namespace halfstar {

SongPreview::SongPreview(QObject* parent) : QObject(parent) {
    m_watch.setInterval(100);
    connect(&m_watch, &QTimer::timeout, this, [this] {
        if (m_preparing || App::get().engine().isPreviewing()) return;
        m_watch.stop();
        m_current.clear();
        emit changed();
    });
}

void SongPreview::toggle(const QString& id) {
    const bool again = id == m_current;
    stop();
    if (again || id.isEmpty()) return;
    m_current = id;
    emit changed();
    // One that is being prepared notices that another is wanted, and gives way
    if (!m_preparing) QMetaObject::invokeMethod(this, &SongPreview::next, Qt::QueuedConnection);
}

void SongPreview::stop() {
    if (m_current.isEmpty()) return;
    m_current.clear();
    m_watch.stop();
    App::get().engine().stopPreview();
    emit changed();
}

void SongPreview::next() {
    if (m_preparing) return;
    while (!m_current.isEmpty()) {
        const QString id = m_current;
        QString file = m_known.value(id);
        if (file.isEmpty()) {
            m_preparing = true;
            emit changed();
            file = render(id);
            m_preparing = false;
            if (!file.isEmpty()) m_known.insert(id, file);
        }
        if (id != m_current) continue;      // another one meanwhile, or none
        if (file.isEmpty()) m_current.clear();
        else {
            App::get().engine().previewSample(file);
            m_watch.start();
        }
        break;
    }
    emit changed();
}

QString SongPreview::render(const QString& id) {
    // Not on the stack: an engine is larger than what Windows gives
    const auto project = std::make_unique<Project>();
    Project& song = *project;
    buildFromTemplate(song, id);
    if (song.clips.empty()) return {};
    const auto own = std::make_unique<AudioEngine>(song);
    AudioEngine& engine = *own;
    engine.prepareOffline(App::get().engine().sampleRate());        // the same, or every sound in memory would be read again
    AudioEngine::ExportOptions opt;
    opt.part = AudioEngine::ExportOptions::Part::Section;
    opt.wavPath = m_folder.filePath(QStringLiteral("%1.wav").arg(++m_count));
    opt.tailSeconds = 0.5;
    opt.level = AudioEngine::ExportOptions::Level::Loudness;        // all as loud as each other
    opt.lufs = -16.f;
    QString error;
    const bool ok = engine.exportSong(opt, [&](double) { QCoreApplication::processEvents(); return m_current == id; }, &error);
    return ok ? opt.wavPath : QString();
}

} // namespace halfstar

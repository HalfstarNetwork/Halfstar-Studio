#include "Splitter.h"
#include "audio/Sample.h"
#include "core/App.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <cmath>

namespace halfstar {

std::vector<int> separation::toTracks(Project& p, int track, const QString& file, const std::vector<std::pair<QString, QString>>& parts) {
    const Track* source = p.track(track);
    if (!source || track == MASTER_ID) return {};
    Track like;
    like.kind = TrackKind::Audio;
    like.volume = source->volume;
    like.pan = source->pan;
    like.delay = source->delay;
    like.muted = source->muted;
    like.output = source->output;
    like.sends = source->sends;
    const QString name = source->name;
    std::vector<Clip> clips;
    for (Clip& c : p.clips)
        if (c.type == ClipType::Audio && c.track == track && c.audioPath == file && !c.muted) { clips.push_back(c); c.muted = true; }
    std::vector<int> made;
    int at = p.trackIndex(track);
    for (const auto& [part, path] : parts) {
        Track t = like;
        t.id = p.newId();
        t.name = p.uniqueTrackName(name + QLatin1Char(' ') + part);
        t.color = Project::paletteColor(++at);
        made.push_back(p.insertTrack(at, t));
        for (Clip c : clips) {
            c.id = p.newId();
            c.track = made.back();
            c.audioPath = path;
            if (!c.sung.empty()) { c.sung.clear(); c.takes = 1; c.take = c.takeLength = 0; }    // the other takes were not split
            c.color = {};
            if (!c.name.isEmpty()) c.name += QLatin1Char(' ') + part;
            p.clips.push_back(std::move(c));
        }
    }
    ++p.structureVersion;
    return made;
}

QVariantList Splitter::ways() const {
    const auto way = [](const char* name, const char* hint) { return QVariantMap { { "name", QLatin1String(name) }, { "hint", QLatin1String(hint) } }; };
    return { way("Drums and notes", "To change the drums of a loop, or to play its chords without them. A long 808 is a note."),
             way("Drums, bass and the rest", "To write your own bass under a sample."),
             way("Voice and music", "For songs with the voice in the middle of the stereo image. What else is in the middle comes with it."),
             way("Middle and sides", "What is the same on both sides, and what is only on one or the other.") };
}

QString Splitter::sound() const { return QFileInfo(m_path).completeBaseName(); }

void Splitter::start() {
    auto& a = App::get();
    if (!m_busy) {
        auto g = a.project().lock();
        const Clip* c = a.project().clip(a.selectedClip());
        m_path = c && c->type == ClipType::Audio ? c->audioPath : QString();
        m_clip = m_path.isEmpty() ? 0 : c->id;
        m_problem.clear();
    }
    if (m_path.isEmpty()) { emit a.statusMessage(QStringLiteral("Click an audio clip in the Arrangement first.")); return; }
    emit changed();
    emit openRequested();
}

void Splitter::split() {
    if (m_busy || m_path.isEmpty()) return;
    m_busy = true;
    m_stop = false;
    m_progress = 0;
    m_problem.clear();
    emit changed();
    const QString folder = App::get().engine().recordingsDir();
    m_pool.start([this, path = m_path, folder, way = separation::Way(m_way)] {
        std::vector<Part> parts;
        QString problem;
        QString error;
        const SamplePtr s = SampleCache::instance().get(path, &error);
        const bool stereo = way == separation::Way::VoiceMusic || way == separation::Way::MiddleSides;
        separation::Stereo sound;
        if (s) sound = { s->left, s->right };
        if (!s || !s->frames()) problem = QStringLiteral("The sound of this clip could not be read.");
        else if (stereo && separation::isMono(sound)) problem = QStringLiteral("This sound is in mono: the same on both sides, so there is nothing to tell apart that way.");
        else {
            int told = 0;
            const auto pieces = separation::split(sound, s->sampleRate, way, [&](double x) {
                m_progress = x;
                if (const int percent = int(x * 100); percent != told) { told = percent; QMetaObject::invokeMethod(this, &Splitter::progressChanged, Qt::QueuedConnection); }
                return !m_stop;
            });
            const QDir dir(folder);
            for (const auto& piece : pieces) {
                const QString base = QFileInfo(path).completeBaseName() + QLatin1Char(' ') + piece.name;
                QString file = dir.filePath(base + QStringLiteral(".wav"));
                for (int i = 2; QFileInfo::exists(file); ++i) file = dir.filePath(QStringLiteral("%1 %2.wav").arg(base).arg(i));
                parts.push_back({ piece.name, file });
                // In 32 bits: a part can be louder than the whole
                if (!SampleCache::writeWav(file, piece.sound.left.data(), piece.sound.right.data(), int(piece.sound.left.size()), int(std::lround(s->sampleRate)), 32, &error)) {
                    problem = QStringLiteral("The parts could not be written: %1").arg(error);
                    break;
                }
            }
            if (!problem.isEmpty()) { for (const Part& p : parts) QFile::remove(p.path); parts.clear(); }
        }
        QMetaObject::invokeMethod(this, [this, parts, problem] { finish(parts, problem); }, Qt::QueuedConnection);
    });
}

void Splitter::finish(const std::vector<Part>& parts, const QString& problem) {
    auto& a = App::get();
    m_busy = false;
    m_problem = problem;
    std::vector<int> tracks;
    if (!parts.empty()) {
        std::vector<std::pair<QString, QString>> files;
        for (const Part& p : parts) files.push_back({ p.name, p.path });
        auto g = a.project().lock();
        // The song may have changed in the meantime
        const Clip* c = a.project().clip(m_clip);
        if (c && c->type == ClipType::Audio && c->audioPath == m_path) tracks = separation::toTracks(a.project(), c->track, m_path, files);
        if (tracks.empty()) m_problem = QStringLiteral("The clip is not there any more.");
    }
    if (tracks.empty()) {
        for (const Part& p : parts) QFile::remove(p.path);
        emit changed();
        return;
    }
    a.notifyChanged(true);
    a.selectTrack(tracks.front());
    a.commit(QStringLiteral("Split a sound"));
    emit a.statusMessage(QStringLiteral("Each part has its own track. The original clip is still there, muted."));
    emit changed();
    emit done();
}

} // namespace halfstar

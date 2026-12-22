#include "ChoirBoard.h"
#include "core/App.h"

#include <QCursor>
#include <QFileInfo>
#include <QGuiApplication>
#include <algorithm>

namespace halfstar {

static const QString NOTHING = QStringLiteral("No sung note was heard in this sound. It works with one voice at a time, without music behind it.");

QVariantList ChoirBoard::parts() const {
    QVariantList out;
    for (int i = 0; i < int(choir::parts().size()); ++i) {
        const auto& part = choir::parts()[size_t(i)];
        out << QVariantMap { { "name", QString::fromLatin1(part.name) }, { "hint", QString::fromLatin1(part.hint) }, { "chosen", m_parts.count(i) > 0 } };
    }
    return out;
}

void ChoirBoard::choose(int part, bool on) {
    if (on) m_parts.insert(part);
    else m_parts.erase(part);
    emit changed();
}

void ChoirBoard::start() {
    auto& a = App::get();
    QString path;
    {
        auto g = a.project().lock();
        const Clip* c = a.project().clip(a.selectedClip());
        if (c && c->type == ClipType::Audio) {
            path = c->audioPath;
            m_clip = c->id;
            m_sound = c->name.isEmpty() ? QFileInfo(path).completeBaseName() : c->name;
            m_count = int(std::count_if(a.project().clips.begin(), a.project().clips.end(), [&](const Clip& o) { return o.track == c->track && o.type == ClipType::Audio; }));
        }
    }
    if (path.isEmpty()) { emit a.statusMessage(QStringLiteral("Click a recorded voice in the Arrangement first.")); return; }
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const auto contour = voice::contourOf(path);
    const bool sung = contour && !voice::notes(*contour).empty();
    QGuiApplication::restoreOverrideCursor();
    if (!sung) { emit a.statusMessage(NOTHING); return; }
    m_whole = false;
    emit changed();
    emit openRequested();
}

bool ChoirBoard::write() {
    auto& a = App::get();
    choir::Options o;
    o.parts = m_parts;
    std::set<QString> files;
    {
        auto g = a.project().lock();
        const Clip* picked = a.project().clip(m_clip);
        if (!picked) return false;
        for (const Clip& c : a.project().clips)
            if (c.type == ClipType::Audio && (c.id == m_clip || (m_whole && c.track == picked->track))) { o.clips.push_back(c.id); files.insert(c.audioPath); }
    }
    // Long recordings take a few seconds, the project is not held meanwhile
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    choir::Heard heard;
    for (const QString& f : files) if (const auto c = voice::contourOf(f)) heard[f] = voice::notes(*c);
    int track;
    { auto g = a.project().lock(); track = choir::write(a.project(), heard, o); }
    QGuiApplication::restoreOverrideCursor();
    if (!track) { emit a.statusMessage(NOTHING); return false; }
    a.notifyChanged(true);
    a.selectTrack(track);
    a.commit(QStringLiteral("Backing vocals"));
    emit a.statusMessage(QStringLiteral("Backing vocals are added, quieter than the voice. To change one of their notes, click a clip and open the Voice tab."));
    return true;
}

} // namespace halfstar

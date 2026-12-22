#include "ChopBoard.h"
#include "Songwriter.h"
#include "core/App.h"
#include "core/Section.h"
#include "core/Warp.h"

#include <QCursor>
#include <QFileInfo>
#include <QGuiApplication>
#include <algorithm>
#include <cmath>

namespace halfstar {

QStringList ChopBoard::chops() const {
    QStringList out;
    for (const auto& c : m_chops) out << QStringLiteral("%1  ·  %2 s").arg(noteName(int(std::lround(c.pitch)))).arg(c.to - c.from, 0, 'f', 1);
    return out;
}

QStringList ChopBoard::styles() const {
    QStringList out;
    for (int i = 0; i < int(songwriter::MelodyStyle::Count); ++i) out << songwriter::melodyStyleName(songwriter::MelodyStyle(i));
    return out;
}

void ChopBoard::start() {
    auto& a = App::get();
    Clip c;
    double bpm;
    {
        auto g = a.project().lock();
        const Clip* picked = a.project().clip(a.selectedClip());
        if (picked) c = *picked;
        bpm = a.project().tempoAt(c.start);
        m_place = section::text(a.project());
    }
    if (c.type != ClipType::Audio || c.audioPath.isEmpty()) { emit a.statusMessage(QStringLiteral("Click an audio clip in the Arrangement first: a voice, or anything that sings.")); return; }
    m_path = c.audioPath;
    m_name = c.name.isEmpty() ? QFileInfo(m_path).completeBaseName().left(18) : c.name;
    if (!c.tempoSync || c.sourceBpm <= 1) { c.sourceBpm = bpm; c.warp.clear(); }
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    m_sound = SampleCache::instance().get(m_path);
    const auto contour = m_sound ? voice::contourOf(m_path) : nullptr;
    m_chops = contour ? halfstar::chops::find(*contour, warp::secondsAt(c, c.offset), warp::secondsAt(c, c.offset + c.length)) : std::vector<halfstar::chops::Chop> {};
    QGuiApplication::restoreOverrideCursor();
    if (m_chops.empty()) { emit a.statusMessage(QStringLiteral("No syllable that holds a note was heard in this clip. It works with one voice, or an instrument that plays one note at a time.")); return; }
    // The longest one is chosen to begin with
    m_chosen = int(std::max_element(m_chops.begin(), m_chops.end(), [](const auto& x, const auto& y) { return x.to - x.from < y.to - y.from; }) - m_chops.begin());
    emit changed();
    emit openRequested();
}

edit::NewSample ChopBoard::cut(int i) const {
    const auto& c = m_chops[size_t(i)];
    const double all = std::max(0.001, m_sound->seconds());
    return edit::normalize(*edit::crop(*m_sound, c.from / all, c.to / all));
}

void ChopBoard::choose(int i) {
    if (i < 0 || i >= int(m_chops.size())) return;
    m_chosen = i;
    emit changed();
    const QString file = m_listen.filePath(QStringLiteral("%1.wav").arg(++m_heard));
    const auto s = cut(i);
    if (SampleCache::writeWav(file, s->left.data(), s->right.data(), s->frames(), int(std::lround(s->sampleRate)))) App::get().engine().previewSample(file);
}

void ChopBoard::stop() { App::get().engine().stopPreview(); }

bool ChopBoard::write() {
    if (m_chosen >= int(m_chops.size())) return false;
    auto& a = App::get();
    stop();
    QString error;
    const QString file = edit::save(*cut(m_chosen), m_path, a.engine().recordingsDir(), &error);
    if (file.isEmpty()) { emit a.statusMessage(error); return false; }
    int track;
    { auto g = a.project().lock(); track = halfstar::chops::write(a.project(), m_name + QStringLiteral(" chop"), file, m_chops[size_t(m_chosen)].pitch, { m_style, ++m_seed, m_hold }); }
    a.notifyChanged(true);
    a.selectTrack(track);
    a.commit(QStringLiteral("Vocal chop"));
    emit a.statusMessage(QStringLiteral("The voice is an instrument now: play it, or change its melody in the Piano roll. Undo and ask again for another melody."));
    return true;
}

} // namespace halfstar

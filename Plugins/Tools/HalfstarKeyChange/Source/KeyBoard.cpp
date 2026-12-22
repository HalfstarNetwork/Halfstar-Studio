#include "KeyBoard.h"
#include "audio/Sample.h"
#include "audio/SampleAnalysis.h"
#include "core/App.h"
#include "core/Section.h"

#include <QCursor>
#include <QGuiApplication>
#include <algorithm>

namespace halfstar {

static QString nameOf(int root, ScaleType scale) {
    return scale == ScaleType::None ? QString() : noteName(((root % 12) + 12) % 12).chopped(1) + QLatin1Char(' ') + scaleName(scale).toLower();
}

QString KeyBoard::from() const { return nameOf(m_root, m_scale); }
QString KeyBoard::to() const { return nameOf(m_root + m_change.by, m_change.section || !m_choice ? m_scale : m_scales[size_t(m_choice - 1)]); }

QStringList KeyBoard::scales() const {
    QStringList out { QStringLiteral("As it is") };
    for (const ScaleType s : m_scales) out << scaleName(s);
    return out;
}

bool KeyBoard::recordings() const { return std::any_of(m_targets.begin(), m_targets.end(), [](const Target& t) { return t.on && t.recorded; }); }

QVariantList KeyBoard::tracks() const {
    QVariantList out;
    for (const Target& t : m_targets) out << QVariantMap { { "id", t.track }, { "name", t.name }, { "color", t.color }, { "on", t.on } };
    return out;
}

void KeyBoard::setBy(int by) { m_change.by = std::clamp(by, -12, 12); emit changed(); }
void KeyBoard::setSection(bool on) { m_change.section = on; emit changed(); }
void KeyBoard::setScale(int i) { m_choice = std::clamp(i, 0, int(m_scales.size())); emit changed(); }
void KeyBoard::toggleTrack(int track) { for (Target& t : m_targets) if (t.track == track) t.on = !t.on; emit changed(); }

void KeyBoard::start() {
    auto& a = App::get();
    struct Recorded { size_t target; QString file; };
    std::vector<Recorded> recorded;
    m_targets.clear();
    m_scales.clear();
    m_change = {};
    m_choice = 0;
    {
        auto g = a.project().lock();
        const Project& p = a.project();
        m_root = p.scaleRoot;
        m_scale = p.scale;
        m_place = section::text(p);
        for (int s = 1; s < int(ScaleType::Count); ++s) if (ScaleType(s) != p.scale && keychange::canBecome(p.scale, ScaleType(s))) m_scales.push_back(ScaleType(s));
        for (const Track& t : p.tracks) {
            const auto played = std::find_if(p.clips.begin(), p.clips.end(), [&](const Clip& c) { return c.track == t.id && c.type != ClipType::Automation; });
            if (t.kind == TrackKind::Bus || played == p.clips.end()) continue;
            const bool audio = t.kind == TrackKind::Audio;
            if (audio) recorded.push_back({ m_targets.size(), played->audioPath });
            m_targets.push_back({ t.id, t.name, t.color, !audio && keychange::melodic(t), audio });
        }
    }
    if (m_targets.empty()) { emit a.statusMessage(QStringLiteral("There is nothing to move yet.")); return; }
    // A recording moves when notes are heard in it: a voice or a guitar, not a drum loop
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    for (const Recorded& r : recorded)
        if (const SamplePtr s = SampleCache::instance().get(r.file)) { const auto key = analysis::key(*s); m_targets[r.target].on = key.valid() && key.melodic >= 0.65f; }
    QGuiApplication::restoreOverrideCursor();
    emit changed();
    emit openRequested();
}

void KeyBoard::apply() {
    auto& a = App::get();
    m_change.tracks.clear();
    for (const Target& t : m_targets) if (t.on) m_change.tracks.insert(t.track);
    m_change.scale = m_choice ? m_scales[size_t(m_choice - 1)] : ScaleType::None;
    const QString now = to();
    bool done;
    { auto g = a.project().lock(); done = keychange::apply(a.project(), m_change); }
    if (!done) { emit a.statusMessage(QStringLiteral("Nothing changed: choose how far to go, and at least one track.")); return; }
    a.notifyChanged(true);
    emit a.notesChanged(0);
    a.commit(QStringLiteral("Change the key"));
    emit a.statusMessage(m_change.section ? QStringLiteral("%1 are now %2 semitones %3.").arg(m_place).arg(std::abs(m_change.by)).arg(m_change.by > 0 ? QStringLiteral("higher") : QStringLiteral("lower"))
                         : now.isEmpty() ? QStringLiteral("The song was moved.") : QStringLiteral("The song is now in %1.").arg(now));
}

} // namespace halfstar

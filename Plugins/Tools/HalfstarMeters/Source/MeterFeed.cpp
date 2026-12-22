#include "MeterFeed.h"
#include "core/App.h"
#include "ui/Theme.h"
#include "ui/widgets/Meter.h"

namespace halfstar {

MeterFeed& MeterFeed::instance() {
    static auto* feed = new MeterFeed;      // the interface owns nothing of it, and it ends with the app
    return *feed;
}

MeterFeed::MeterFeed() {
    connect(&App::get(), &App::projectChanged, this, &MeterFeed::rebuild);
    connect(&App::get(), &App::trackSelected, this, &MeterFeed::rebuild);
    connect(&UiClock::instance(), &UiClock::tick, this, &MeterFeed::read);
    rebuild();
}

int MeterFeed::placeOf(int id) const {
    for (qsizetype i = 0; i < m_sources.size(); ++i) if (m_sources[i].toMap().value(QStringLiteral("id")).toInt() == id) return int(i);
    return 0;
}

void MeterFeed::setSource(int place) {
    if (place < 0 || place >= m_sources.size()) return;
    m_wanted = m_sources[place].toMap().value(QStringLiteral("id")).toInt();
    rebuild();
}

void MeterFeed::setOther(int place) {
    m_other = place <= 0 || place >= m_sources.size() ? -1 : m_sources[place].toMap().value(QStringLiteral("id")).toInt();
    rebuild();
}

void MeterFeed::setPaused(bool on) {
    if (on == m_paused) return;
    m_paused = on;
    emit changed();
}

void MeterFeed::setOn(bool on) {
    if (on == m_on) return;
    m_on = on;
    rebuild();
}

// The tracks changed, or what is looked at
void MeterFeed::rebuild() {
    auto& a = App::get();
    QVariantList sources { QVariantMap { { "id", SELECTED }, { "name", QStringLiteral("Selected track") } }, QVariantMap { { "id", MASTER_ID }, { "name", QStringLiteral("Master") } } };
    int ids[2] { Scope::NOBODY, Scope::NOBODY };
    QString name;
    {
        auto g = a.project().lock();
        const Project& p = a.project();
        for (const Track& t : p.tracks) sources << QVariantMap { { "id", t.id }, { "name", QStringLiteral("%1 · %2").arg(p.trackNumber(t.id)).arg(t.name) } };
        if (m_wanted > 0 && !p.track(m_wanted)) m_wanted = MASTER_ID;
        if (m_other > 0 && !p.track(m_other)) m_other = -1;
        ids[0] = m_wanted == SELECTED ? a.selectedTrack() : m_wanted;
        if (m_other >= 0) ids[1] = m_other;
        for (int i = 0; i < 2; ++i) {
            const Track* t = ids[i] > 0 ? p.track(ids[i]) : nullptr;
            m_colors[i] = t && t->color.isValid() ? t->color : Theme::c().accent;
            if (!i) name = t ? t->name : QStringLiteral("Master");
        }
    }
    bool other = false;
    for (int i = 0; i < AudioEngine::WATCHED; ++i) {
        Scope& scope = a.engine().watched(i);
        const int id = m_on ? ids[i] : Scope::NOBODY;
        if (scope.track() == id) continue;
        scope.watch(id);
        m_seen[i] = scope.head();
        m_fresh[i].clear();
        other = true;
    }
    if (other) emit restarted();
    if (sources == m_sources && name == m_name && !other) return;
    m_sources = sources;
    m_name = name;
    emit changed();
}

void MeterFeed::read() {
    if (!m_on) return;
    auto& engine = App::get().engine();
    {
        auto g = App::get().project().lock();
        m_ticksPerSample = App::get().project().tempoAt(std::max(0.0, engine.positionTicks())) * PPQ / 60 / engine.sampleRate();
    }
    bool any = false;
    for (int i = 0; i < AudioEngine::WATCHED; ++i) {
        const Scope& scope = engine.watched(i);
        const unsigned head = scope.head();
        // After a pause of the interface, the oldest samples are already gone
        const unsigned count = std::min(head - m_seen[i], unsigned(Scope::SIZE / 2));
        m_fresh[i].clear();
        if (!m_paused) for (unsigned k = head - count; k != head; ++k) m_fresh[i].push_back(scope.at(k));
        m_seen[i] = head;
        any |= count > 0;
    }
    if (any && !m_paused) emit fed();
}

} // namespace halfstar

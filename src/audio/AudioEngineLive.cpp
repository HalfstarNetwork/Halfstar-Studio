// The part of the engine that plays clips launched by hand (see core/Live.h)
#include "AudioEngine.h"

#include <algorithm>
#include <cmath>

namespace halfstar {

constexpr int ENDLESS = 1 << 29;       // ticks

static double nextOn(double tick, int grid) { return grid <= 0 ? tick : std::ceil(tick / grid - 1e-6) * grid; }

void AudioEngine::launch(const std::vector<std::pair<int, int>>& what, int grid) {
    bool start = false;
    {
        auto g = m_project.lock();
        if (!m_liveOn) {
            m_liveBack = m_position;
            m_launched.clear();
            m_heard.clear();
            m_heard.reserve(4096);
            if (!m_playing) { m_position = 0; start = true; }
            m_liveFrom = m_playing ? nextOn(m_position, grid) : 0;
            m_liveMap = TempoMap(m_project.tempoAt(m_position));
            m_liveOn = true;
        }
        // The first clips begin together, where the song gives way to them
        const double now = m_position, at = now < m_liveFrom ? m_liveFrom.load() : m_playing ? nextOn(now, grid) : now;
        for (const auto& [track, clip] : what) {
            Launched& l = m_launched[track];
            if (!clip && !l.clip) { l.next = -1; continue; }
            l.next = clip;
            l.at = std::max(at, l.clip ? l.from : 0.0);
        }
    }
    if (start) play();
    emit transportChanged();
}

// The song is locked
void AudioEngine::endLive() {
    if (!m_liveOn) return;
    for (const auto& [track, l] : m_launched) if (l.clip && m_heard.size() < m_heard.capacity()) m_heard.push_back({ track, l.clip, l.from, std::max(l.from, m_position.load()) });
    m_launched.clear();
    m_liveOn = false;
    m_position = m_liveBack;
}

void AudioEngine::leaveLive() {
    if (!m_liveOn) return;
    {
        auto g = m_project.lock();
        endLive();
        for (auto& [id, rt] : m_instruments) {
            if (rt->inst) rt->inst->allNotesOff();
            if (rt->plugin) rt->plugin->allNotesOff();
        }
    }
    emit transportChanged();
}

std::map<int, AudioEngine::Launched> AudioEngine::launched() const {
    auto g = m_project.lock();
    return m_launched;
}

std::vector<live::Heard> AudioEngine::heardLive() const {
    auto g = m_project.lock();
    return m_heard;
}

// The clips launched, from t0 to t1. The song itself is silent
void AudioEngine::renderLaunched(double t0, double t1, int n, double tps) {
    const double limit = t1 - 0.48 * tps;       // as in addClipEvents: a clip that begins later begins in the next block
    for (auto& [track, l] : m_launched) {
        const auto part = [&](int clip, double from, double to) {
            const Clip* found = clip > 0 ? m_project.clip(clip) : nullptr;
            if (!found || found->track != track || to <= from) return;
            Clip c = *found;
            c.muted = false;
            c.start = int(from);
            if (c.type == ClipType::Notes) {
                c.length = to > ENDLESS ? ENDLESS : int(to - from);
                if (const Pattern* p = m_project.pattern(c.patternId)) addClipEvents(c, *p, t0, t1, n, tps);
                return;
            }
            // A sound begins again when its clip ends
            const int length = std::max(TICKS_PER_STEP, found->length), fadeOut = c.fadeOut;
            for (int k = std::max(0, int((t0 - from) / length)); from + double(k) * length < std::min(t1, to); ++k) {
                c.start = int(from) + k * length;
                c.length = int(std::min(double(length), to - c.start));
                c.fadeOut = c.length < length ? 0 : fadeOut;
                renderAudioClip(c, t0, 0, n, tps);
            }
        };
        const bool switches = l.next >= 0 && l.at < t1;
        if (l.clip) part(l.clip, l.from, switches ? l.at : 2.0 * ENDLESS);
        if (!switches) continue;
        if (l.next) part(l.next, l.at, 2.0 * ENDLESS);
        if (l.at >= limit) continue;
        if (l.clip && l.at > l.from && m_heard.size() < m_heard.capacity()) m_heard.push_back({ track, l.clip, l.from, l.at });
        l.clip = l.next;
        l.from = l.at;
        l.next = -1;
    }
}

} // namespace halfstar

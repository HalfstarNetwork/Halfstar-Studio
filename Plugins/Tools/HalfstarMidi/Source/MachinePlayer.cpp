#include "MachinePlayer.h"

#include <algorithm>

namespace halfstar {

using Message = MachinePlayer::Message;

static Message message(const MachinePlayer::Target& t, int status, int a, int b) {
    return { t.port, { uint8_t(status | t.channel), uint8_t(a & 0x7f), uint8_t(b & 0x7f) } };
}
static Message off(const MachinePlayer::Target& t, int key) { return message(t, 0x80, key, 0); }

void MachinePlayer::aim(const std::map<int, Target>& targets, std::vector<Message>& out) {
    if (targets == m_targets) return;
    m_targets = targets;
    std::erase_if(m_held, [&](const Held& h) {
        const auto it = m_targets.find(h.track);
        if (it != m_targets.end() && it->second == h.target) return false;
        out.push_back(off(h.target, h.key));
        return true;
    });
}

void MachinePlayer::take(const MachineEvent& e, std::vector<Message>& out) {
    if (e.kind == MachineEvent::Silence) {
        m_waiting.clear();
        endAll(out);
    } else if (e.at < 0) play(e, out);
    else m_waiting.insert(std::upper_bound(m_waiting.begin(), m_waiting.end(), e, [](const MachineEvent& a, const MachineEvent& b) { return a.at < b.at; }), e);
}

void MachinePlayer::advance(double now, std::vector<Message>& out) {
    const auto due = std::find_if(m_waiting.begin(), m_waiting.end(), [&](const MachineEvent& e) { return e.at > now; });
    for (auto it = m_waiting.begin(); it != due; ++it) play(*it, out);
    m_waiting.erase(m_waiting.begin(), due);
}

void MachinePlayer::endAll(std::vector<Message>& out) {
    for (const Held& h : m_held) out.push_back(off(h.target, h.key));
    m_held.clear();
}

void MachinePlayer::play(const MachineEvent& e, std::vector<Message>& out) {
    const auto it = m_targets.find(e.track);
    if (it == m_targets.end()) return;
    const Target& t = it->second;
    switch (e.kind) {
    case MachineEvent::On:
        // A machine has one note per key: the one that was there ends first, whichever track it came from
        std::erase_if(m_held, [&](const Held& h) {
            if (h.key != e.key || !(h.target == t)) return false;
            out.push_back(off(t, e.key));
            return true;
        });
        out.push_back(message(t, 0x90, e.key, std::clamp(int(std::lround(e.value * 127)), 1, 127)));
        m_held.push_back({ e.track, e.key, e.tag, t });
        break;
    case MachineEvent::Off:
        // ... and its own end, that comes later, does not take the new one with it
        std::erase_if(m_held, [&](const Held& h) {
            if (h.track != e.track || h.key != e.key || h.tag != e.tag) return false;
            out.push_back(off(h.target, h.key));
            return true;
        });
        break;
    case MachineEvent::Bend: {
        const int v = std::clamp(int(std::lround(8192 + e.value * 8192)), 0, 16383);
        out.push_back(message(t, 0xe0, v & 0x7f, v >> 7));
        break;
    }
    case MachineEvent::Modulation: out.push_back(message(t, 0xb0, 1, std::clamp(int(std::lround(e.value * 127)), 0, 127))); break;
    default: break;
    }
}

} // namespace halfstar

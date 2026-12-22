#include "MidiLinks.h"
#include "App.h"
#include "Gestures.h"
#include "Modulation.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace halfstar {

MidiLinks& MidiLinks::instance() {
    static MidiLinks links;
    return links;
}

MidiLinks::MidiLinks() {
    m_rest.setSingleShot(true);
    m_rest.setInterval(600);
    connect(&m_rest, &QTimer::timeout, this, &MidiLinks::finish);
    connect(&App::get(), &App::projectReplaced, this, [this] {
        m_rest.stop();
        m_holds.clear();
        m_learning.clear();
        emit changed();
    });
}

void MidiLinks::learn(const QString& id) {
    if (id == m_learning) return;
    m_learning = id;
    emit changed();
}

void MidiLinks::forget(const QString& id) {
    auto& a = App::get();
    { auto g = a.project().lock(); std::erase_if(a.project().midiLinks, [&](const MidiLink& l) { return l.param == id; }); }
    m_holds.erase(id);
    a.commit(QStringLiteral("Forget the controller"));
    emit a.projectChanged();
    emit changed();
}

QString MidiLinks::describe(const Project& p, const QString& id) {
    for (const MidiLink& l : p.midiLinks)
        if (l.param == id) return QStringLiteral("CC %1, channel %2").arg(l.control).arg(l.channel + 1);
    return {};
}

bool MidiLinks::uses(int channel, int number) const {
    if (!m_learning.isEmpty()) return true;
    auto& p = App::get().project();
    auto g = p.lock();
    return std::any_of(p.midiLinks.begin(), p.midiLinks.end(), [&](const MidiLink& l) { return l.channel == channel && l.control == number; });
}

void MidiLinks::control(int channel, int number, int value) {
    auto& a = App::get();
    const float at = std::clamp(value, 0, 127) / 127.f;
    if (!m_learning.isEmpty()) {
        const QString id = std::exchange(m_learning, QString());
        QString label;
        {
            auto g = a.project().lock();
            auto& links = a.project().midiLinks;
            std::erase_if(links, [&](const MidiLink& l) { return l.param == id; });
            const ParamRef ref = resolveParam(a.project(), id);
            if (ref.valid()) { links.push_back({ channel, number, id }); label = ref.label; }
        }
        if (!label.isEmpty()) {
            m_holds[id] = { at };
            a.commit(QStringLiteral("Learn a controller"));
            emit a.statusMessage(QStringLiteral("CC %1 now moves “%2”.").arg(number).arg(label));
        }
        emit a.projectChanged();
        emit changed();
        return;
    }
    bool moved = false;
    std::vector<std::pair<QString, float>> moves;
    {
        auto g = a.project().lock();
        Project& p = a.project();
        for (const MidiLink& l : p.midiLinks) {
            if (l.channel != channel || l.control != number) continue;
            const ParamRef ref = resolveParam(p, l.param);
            if (!ref.valid()) continue;
            Hold& h = m_holds[l.param];
            // While the song plays the value may be moving: what counts is where it rests
            float now = ref.norm();
            for (const auto& m : p.automated) if (m.param == l.param && *ref.value == m.last) now = ref.info.toNorm(m.resting);
            const float before = std::exchange(h.position, at);
            if (h.held && std::abs(now - h.written) > 0.01f) h.held = false;    // moved by something else meanwhile
            if (!h.held) h.held = std::abs(at - now) < 0.03f || (before >= 0 && (before - now) * (at - now) <= 0);
            if (!h.held) continue;
            const float v = ref.info.toValue(at);
            moves.push_back({ l.param, v });
            h.written = ref.info.toNorm(v);
            m_moved = ref.label;
            moved = true;
        }
    }
    for (const auto& [id, v] : moves) Gestures::instance().set(id, v, false);
    if (moved && !Gestures::instance().writing()) m_rest.start();
}

void MidiLinks::finish() { App::get().commit(QStringLiteral("Adjust %1").arg(m_moved)); }

} // namespace halfstar

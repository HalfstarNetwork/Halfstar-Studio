#include "MidiLinks.h"
#include "App.h"
#include "Gestures.h"
#include "Live.h"
#include "Modulation.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace halfstar {

MidiLinks& MidiLinks::instance() {
    static MidiLinks links;
    return links;
}

static QString nameOf(int control) {
    if (control == MidiLink::PRESSURE) return QStringLiteral("Pressure of the keys");
    return control >= MidiLink::NOTE ? QStringLiteral("Pad %1").arg(noteName(control - MidiLink::NOTE)) : QStringLiteral("CC %1").arg(control);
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
    connect(&App::get(), &App::projectChanged, this, &MidiLinks::listen);
    connect(this, &MidiLinks::changed, this, &MidiLinks::listen);
    listen();
}

void MidiLinks::listen() {
    auto& p = App::get().project();
    auto g = p.lock();
    m_waitsNote = live::isParam(m_learning);
    std::vector<bool> on(m_notes.size(), false);
    for (const MidiLink& l : p.midiLinks) if (l.isNote()) on[size_t(l.channel * 128 + l.control - MidiLink::NOTE)] = true;
    for (size_t i = 0; i < on.size(); ++i) m_notes[i] = on[i];
}

QString MidiLinks::label(const Project& p, const QString& id) {
    if (live::isParam(id)) return live::paramLabel(p, id);
    const ParamRef ref = resolveParam(const_cast<Project&>(p), id);
    return ref.valid() ? ref.label : QString();
}

void MidiLinks::note(int channel, int key) { control(channel, MidiLink::NOTE + key, 127); }

void MidiLinks::pressure(int channel, int value) {
    // It launches nothing, and a light touch is not enough to learn it: a key is pressed for other reasons
    if (live::isParam(m_learning) || (!m_learning.isEmpty() && value < 40)) return;
    control(channel, MidiLink::PRESSURE, value);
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
        if (l.param == id) return nameOf(l.control) + QStringLiteral(", channel %1").arg(l.channel + 1);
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
            // One pad launches one thing
            if (live::isParam(id)) std::erase_if(links, [&](const MidiLink& l) { return l.channel == channel && l.control == number; });
            label = MidiLinks::label(a.project(), id);
            if (!label.isEmpty()) links.push_back({ channel, number, id });
        }
        if (!label.isEmpty()) {
            if (number != MidiLink::PRESSURE) m_holds[id] = { at };
            a.commit(QStringLiteral("Learn a controller"));
            emit a.statusMessage(nameOf(number) + (live::isParam(id) ? QStringLiteral(" now launches “%1”.") : QStringLiteral(" now moves “%1”.")).arg(label));
        }
        emit a.projectChanged();
        emit changed();
        return;
    }
    bool moved = false;
    std::vector<std::pair<QString, float>> moves;
    QStringList launches;
    {
        auto g = a.project().lock();
        Project& p = a.project();
        for (const MidiLink& l : p.midiLinks) {
            if (l.channel != channel || l.control != number) continue;
            if (live::isParam(l.param)) {       // a button that sends a controller launches when it goes down
                const float before = std::exchange(m_holds[l.param].position, at);
                if (at >= 0.5f && (before < 0.5f || number >= MidiLink::NOTE)) launches << l.param;
                continue;
            }
            const ParamRef ref = resolveParam(p, l.param);
            if (!ref.valid()) continue;
            Hold& h = m_holds[l.param];
            if (number == MidiLink::PRESSURE) {
                if (h.rest < 0) {
                    if (at <= 0) continue;
                    h.before = *ref.value;
                    for (const auto& m : p.automated) if (m.param == l.param && *ref.value == m.last) h.before = m.resting;
                    h.rest = ref.info.toNorm(h.before);
                }
                moves.push_back({ l.param, at > 0 ? ref.info.toValue(h.rest + (1.f - h.rest) * at) : h.before });
                m_moved = ref.label;
                if (at <= 0) { h.rest = -1.f; moved = true; }       // let go: it is where it was
                continue;
            }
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
    for (const QString& id : launches) emit launched(id);
    for (const auto& [id, v] : moves) Gestures::instance().set(id, v, false, true);
    if (moved && !Gestures::instance().writing()) m_rest.start();
}

void MidiLinks::finish() { App::get().commit(QStringLiteral("Adjust %1").arg(m_moved)); }

} // namespace halfstar

#include "EffectProbe.h"
#include "core/NativePlugins.h"
#include "core/PluginManager.h"
#include "halfstar/kit/Dsp.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace halfstar {

static constexpr double kRate = 48000;
static constexpr int kBlock = EffectProbe::BLOCK;
static constexpr double kPi = 3.14159265358979323846;

EffectProbe::~EffectProbe() {
    m_stop = true;
    if (m_worker.joinable()) m_worker.join();
}

std::unique_ptr<PluginInstance> EffectProbe::load(EffectType type, float sampleRate) {
    const QString bundle = PluginManager::instance().nativeBundle(nativeProvides(type));
    QString error;
    return bundle.isEmpty() ? nullptr : PluginHost::load(bundle, false, sampleRate, kBlock, &error);
}

void EffectProbe::ask(const Request& r) {
    m_next = r;
    if (!m_worker.joinable()) start();
}

void EffectProbe::start() {
    const Request r = *std::exchange(m_next, std::nullopt);
    if (!m_plugin || m_loaded != r.type) {
        m_plugin = load(r.type);
        m_loaded = r.type;
        m_given = nullptr;
    }
    if (!m_plugin) return;
    if (m_given != r.sound) {
        m_given = r.sound;
        if (r.sound) m_plugin->setSound(r.sound->left.data(), r.sound->right.data(), r.sound->frames(), r.sound->sampleRate);
        else m_plugin->setSound(nullptr, nullptr, 0, float(kRate));
    }
    m_worker = std::thread([this, r] {
        m_result = measure(*m_plugin, r, &m_stop);
        QMetaObject::invokeMethod(this, &EffectProbe::done, Qt::QueuedConnection);
    });
}

void EffectProbe::done() {
    m_worker.join();
    m_picture = std::move(m_result);
    if (m_next) start();
    emit measured();
}

EffectProbe::Picture EffectProbe::measure(PluginInstance& plugin, const Request& r, const std::atomic<bool>* stop) {
    Picture out;
    const auto& infos = effectParams(r.type);
    for (size_t i = 0; i < infos.size() && i < r.values.size(); ++i) plugin.setParameter(int(i), infos[i].toNorm(r.values[i]));
    plugin.reset();

    // The sound that it is given, `at` samples after the start of the picture. Before it: what it
    // needs to settle
    const double bpm = std::clamp(r.bpm, 20.0, 400.0), beat = 60.0 / bpm;
    dsp::Rng rng;
    const auto given = [&](long long at) -> float {
        const double t = double(at) / kRate;
        switch (r.test) {
        case Test::Shape: return float(std::sin(2 * kPi * 100 * t));
        case Test::Level: return float(0.5 * std::sin(2 * kPi * 1000 * t));
        case Test::Echoes: return at < 0 || t >= 0.004 ? 0.f : rng.next();
        case Test::Hit: return at < 0 ? 0.f : float((0.65 * std::sin(2 * kPi * 180 * t) + 0.35 * double(rng.next())) * std::min(1.0, t / 0.002) * std::exp(-t * 14));
        }
        return 0;
    };
    double before = 0.25, after = 0.02;
    if (r.test == Test::Level) { before = after = beat * std::max(0.25, r.beats); before = std::max(1.0, std::ceil(0.5 / before)) * before; }
    if (r.test == Test::Echoes) after = 8;
    if (r.test == Test::Hit) after = 0.4;
    const long long first = -std::llround(before * kRate), last = std::llround(after * kRate), late = plugin.latency();

    // One value for each millisecond, or each sample of a wave
    const int step = r.test == Test::Shape ? 1 : int(kRate / 1000);
    const size_t count = size_t(last / step);
    std::vector<float> l(kBlock), rr(kBlock);
    out.left.assign(count, 0.f);
    out.right.assign(count, 0.f);
    if (r.test == Test::Shape || r.test == Test::Hit) out.before.assign(count, 0.f);
    const auto keep = [&](std::vector<float>& to, long long at, float v) {
        if (at < 0 || at >= last) return;
        const size_t i = size_t(at / step);
        if (i >= count) return;
        if (step == 1) to[i] = v;
        else to[i] = std::max(to[i], std::abs(v));
    };
    long long quiet = 0;
    // The song starts with the held note, and turns on itself: the picture is a whole number of times later
    for (long long at = first; at < last + late; at += kBlock) {
        if (stop && *stop) return {};
        for (int i = 0; i < kBlock; ++i) {
            const float v = given(at + i);
            l[size_t(i)] = rr[size_t(i)] = v;
            if (!out.before.empty()) keep(out.before, at + i, v);
        }
        TransportInfo t { bpm, r.test == Test::Level ? double(at - first) / kRate / beat : 0.0, r.test == Test::Level };
        t.offline = true;
        plugin.process(l.data(), rr.data(), kBlock, {}, t);
        float most = 0;
        for (int i = 0; i < kBlock; ++i) {
            keep(out.left, at + i - late, l[size_t(i)]);
            keep(out.right, at + i - late, rr[size_t(i)]);
            most = std::max(most, std::max(std::abs(l[size_t(i)]), std::abs(rr[size_t(i)])));
        }
        // An echo can be far from the one before, but not that far
        quiet = most > 1e-4f || at < 0 ? 0 : quiet + kBlock;
        if (r.test == Test::Echoes && quiet > (long long)(kRate * 2.5)) break;
    }
    out.seconds = double(count) * step / kRate;
    if (r.test == Test::Level) for (auto* side : { &out.left, &out.right }) for (float& v : *side) v *= 2;
    // Echoes: up to the last that is heard, 54 dB under the click
    if (r.test == Test::Echoes) {
        size_t end = 0;
        for (size_t i = 0; i < count; ++i) if (std::max(out.left[i], out.right[i]) > 0.002f) end = i + 1;
        end = std::min(count, std::max<size_t>(60, end + end / 20));
        out.left.resize(end);
        out.right.resize(end);
        out.seconds = double(end) * step / kRate;
    }
    return out;
}

} // namespace halfstar

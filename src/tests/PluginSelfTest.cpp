#include "PluginSelfTest.h"
#include "core/Chains.h"
#include "core/PluginManager.h"
#include "core/Presets.h"
#include "vst/PluginHost.h"

#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <functional>
#include <set>

namespace halfstar {

namespace {

constexpr float kRate = 48000.f;
constexpr int kBlock = 128;

struct Render { float peak = 0, rms = 0, dc = 0; double load = 0; bool finite = true; std::vector<float> l; };

void sendParams(PluginInstance& plug, const std::vector<ParamInfo>& infos, const std::vector<float>& values) {
    for (size_t i = 0; i < infos.size() && i < values.size(); ++i) plug.setParameter(int(i), infos[i].toNorm(values[i]));
}

// Instruments play a four-note chord for a second; effects get a drum-like test signal
Render render(PluginInstance& plug, bool instrument, double seconds, int key) {
    Render r;
    std::vector<float> l(kBlock), rr(kBlock);
    double sum = 0, mean = 0, pos = 0;
    long long count = 0;
    QElapsedTimer clock;
    clock.start();
    const int blocks = int(seconds * kRate / kBlock);
    double ph = 0;
    unsigned seed = 1;
    for (int b = 0; b < blocks; ++b) {
        std::vector<NoteEvent> ev;
        if (instrument) {
            const int off = int(kRate / kBlock);
            for (int k = 0; k < 4; ++k) {
                static const int chord[] = { 0, 3, 7, 12 };
                if (b == 0) ev.push_back({ 0, true, key + chord[k], 0.8f, false, 100 + k });
                if (b == off) ev.push_back({ 0, false, key + chord[k], 0.f, false, 100 + k });
            }
        }
        for (int i = 0; i < kBlock; ++i) {
            float x = 0;
            if (!instrument) {
                const double t = std::fmod((b * kBlock + i) / double(kRate), 0.5);
                ph += (50 + 120 * std::exp(-t * 30)) / kRate;
                seed = seed * 1664525u + 1013904223u;
                x = float(0.5 * std::sin(ph * 2 * M_PI) * std::exp(-t * 6) + 0.1 * (int(seed) / 2147483648.0) * std::exp(-t * 20));
            }
            l[size_t(i)] = rr[size_t(i)] = x;
        }
        TransportInfo ti { 120.0, pos, true };
        plug.process(l.data(), rr.data(), kBlock, ev, ti, nullptr, nullptr);
        pos += kBlock / double(kRate) * 2.0;
        for (int i = 0; i < kBlock; ++i) {
            for (float v : { l[size_t(i)], rr[size_t(i)] }) {
                if (!std::isfinite(v)) { r.finite = false; continue; }
                r.peak = std::max(r.peak, std::abs(v));
                sum += double(v) * v;
                mean += v;
                ++count;
            }
        }
        r.l.insert(r.l.end(), l.begin(), l.end());
    }
    r.load = clock.nsecsElapsed() / 1e9 / seconds;
    r.rms = float(std::sqrt(sum / std::max(1LL, count)));
    r.dc = float(mean / std::max(1LL, count));
    return r;
}

} // namespace

int runPluginSelfTest() {
    int failures = 0;
    {
        // A delay a hair longer than a whole number of samples must not read past the buffer
        dsp::DelayLine d;
        d.resize(1448);
        bool ok = true;
        for (int i = 0; i < 4000; ++i) { d.push(1.f); const float v = d.read(384.00003f); ok &= v == 0.f || std::abs(v - 1.f) < 1e-3f; }
        fprintf(stderr, "%s delay line stays inside its buffer\n", ok ? "PASS" : "FAIL");
        failures += !ok;
    }
    // What the effects are for, measured
    {
        const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
        using Values = std::vector<std::pair<QString, float>>;
        // Runs `seconds` of x through an effect; returns the left and right sides
        const auto run = [&](const QString& name, const Values& set, double seconds, const std::function<float(int)>& x) {
            const QString feature = QStringLiteral("effect:") + name;
            const auto infos = effectParams(effectForFeature(feature));
            QString err;
            auto plug = PluginHost::load(PluginManager::instance().nativeBundle(feature), false, kRate, kBlock, &err);
            std::array<std::vector<float>, 2> out;
            if (!plug || infos.empty()) return out;
            auto values = defaultValues(infos);
            for (const auto& [param, v] : set) for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == param) values[i] = v;
            sendParams(*plug, infos, values);
            std::vector<float> l(kBlock), r(kBlock);
            for (int b = 0; b < int(seconds * kRate / kBlock); ++b) {
                for (int i = 0; i < kBlock; ++i) l[size_t(i)] = r[size_t(i)] = x(b * kBlock + i);
                plug->process(l.data(), r.data(), kBlock, {}, TransportInfo { 120.0, b * kBlock / double(kRate) * 2, true });
                out[0].insert(out[0].end(), l.begin(), l.end());
                out[1].insert(out[1].end(), r.begin(), r.end());
            }
            return out;
        };
        const auto peak = [](const std::vector<float>& x, double from, double to) { float m = 0; for (size_t i = size_t(from * kRate); i < size_t(to * kRate) && i < x.size(); ++i) m = std::max(m, std::abs(x[i])); return m; };
        const auto tone = [](double hz, float level) { return [=](int i) { return level * float(std::sin(2 * M_PI * hz * i / kRate)); }; };
        const Values ess { { QStringLiteral("Threshold"), -30.f }, { QStringLiteral("Range"), 12.f } };
        const float s = peak(run(QStringLiteral("De-esser"), ess, 1, tone(9000, 0.5f))[0], 0.5, 1), voice = peak(run(QStringLiteral("De-esser"), ess, 1, tone(400, 0.5f))[0], 0.5, 1);
        fprintf(stderr, "     “s” %.3f, voice %.3f\n", double(s), double(voice));
        check(s < 0.2f && s > 0.08f && std::abs(voice - 0.5f) < 0.02f, "De-esser: turns down the “s”, not the voice");
        const auto hit = [&](float level) { return [=](int i) { const double t = std::fmod(i / double(kRate), 0.5); return level * float(std::sin(2 * M_PI * 200 * t) * std::exp(-t * 8)); }; };
        const auto dry = [&](float a, float b) { return run(QStringLiteral("Transient"), { { QStringLiteral("Attack"), a }, { QStringLiteral("Sustain"), b } }, 2, hit(0.2f))[0]; };
        const auto plain = dry(0, 0), punchy = dry(1, 0), tight = dry(0, -1);
        fprintf(stderr, "     attack %.3f -> %.3f, tail %.3f -> %.3f\n", double(peak(plain, 1, 1.01)), double(peak(punchy, 1, 1.01)), double(peak(plain, 1.3, 1.5)), double(peak(punchy, 1.3, 1.5)));
        check(peak(plain, 1, 1.01) * 1.5f < peak(punchy, 1, 1.01) && std::abs(peak(punchy, 1.3, 1.5) / peak(plain, 1.3, 1.5) - 1) < 0.1f, "Transient: more attack, the same tail");
        check(peak(tight, 1.3, 1.5) < peak(plain, 1.3, 1.5) * 0.5f && std::abs(peak(tight, 1, 1.005) / peak(plain, 1, 1.005) - 1) < 0.15f, "Transient: a shorter tail, the same attack");
        const Values pan { { QStringLiteral("Sync"), 6.f }, { QStringLiteral("Depth"), 1.f }, { QStringLiteral("Auto-pan"), 1.f } };
        const auto sides = run(QStringLiteral("Tremolo"), pan, 2, tone(1000, 0.5f));
        check(peak(sides[0], 1.0, 1.01) > 0.45f && peak(sides[1], 1.0, 1.01) < 0.05f && peak(sides[0], 1.25, 1.26) < 0.05f && peak(sides[1], 1.25, 1.26) > 0.45f, "Tremolo: auto-pan on the beat");
        const Values notch { { QStringLiteral("Type"), 0.f }, { QStringLiteral("Depth"), 0.f }, { QStringLiteral("Feedback"), 0.f }, { QStringLiteral("Centre"), 1000.f } };
        // four stages turn the phase by 180 degrees at tan(22.5) of the centre: the dry sound is cancelled there
        check(peak(run(QStringLiteral("Phaser"), notch, 1, tone(1000 * std::tan(M_PI / 8), 0.5f))[0], 0.5, 1) < 0.03f && peak(run(QStringLiteral("Phaser"), notch, 1, tone(1000, 0.5f))[0], 0.5, 1) > 0.45f, "Phaser: notches where they should be");
    }
    auto report = [&](bool ok, const QString& what, const Render& r) {
        fprintf(stderr, "%s %-44s peak %.2f  rms %.3f  cpu %.1f %%\n", ok ? "PASS" : "FAIL", qPrintable(what), double(r.peak), double(r.rms), r.load * 100);
        failures += !ok;
    };
    auto check = [&](const QString& feature, const QString& kind, const std::vector<ParamInfo>& infos, bool instrument) {
        QString err;
        const QString bundle = PluginManager::instance().nativeBundle(feature);
        QList<presets::Preset> all = presets::list(kind);
        presets::Preset defaults;
        defaults.name = QStringLiteral("(defaults)");
        all.prepend(defaults);
        for (const auto& p : all) {
            if (!p.name.startsWith('(') && !p.factory) continue;
            auto plug = PluginHost::load(bundle, instrument, kRate, kBlock, &err);
            if (!plug || infos.empty()) {
                fprintf(stderr, "FAIL %s: %s\n", qPrintable(feature), infos.empty() ? "no parameters" : qPrintable(err));
                ++failures;
                return;
            }
            std::vector<float> values = defaultValues(infos);
            presets::apply(p, values);
            sendParams(*plug, infos, values);
            const Render r = render(*plug, instrument, 2.0, kind == QStringLiteral("808") ? 36 : 48);
            // audible, no runaway level, no DC offset, and light enough to use many of them
            report(r.finite && r.rms > 0.002f && r.peak < 4.f && std::abs(r.dc) < 0.05f && r.load < 0.9, kind + QStringLiteral(" / ") + p.name, r);
        }
    };
    // Effect chains: ours name effects and settings that exist, and come back the same once saved
    {
        const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
        bool ok = true;
        int count = 0;
        for (const auto& c : chains::list()) {
            if (!c.factory) continue;
            ++count;
            QStringList missing;
            const auto effects = chains::load(c, &missing);
            QFile f(c.path);
            const QJsonArray written = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object()["effects"].toArray() : QJsonArray();
            bool good = missing.isEmpty() && !effects.empty() && qsizetype(effects.size()) == written.size();
            for (qsizetype i = 0; good && i < written.size(); ++i) {
                const QJsonObject values = written[i].toObject()["values"].toObject();
                const auto& infos = effectParams(effects[size_t(i)].type);
                for (auto it = values.begin(); it != values.end(); ++it) {
                    const auto p = std::find_if(infos.begin(), infos.end(), [&](const ParamInfo& x) { return x.name == it.key(); });
                    // the setting exists, and the value is within its limits
                    good &= p != infos.end() && std::abs(effects[size_t(i)].params[size_t(p - infos.begin())] - float(it->toDouble())) < 0.01f * std::max(1.f, std::abs(float(it->toDouble())));
                    if (!good) { fprintf(stderr, "     %s: %s\n", qPrintable(c.name), qPrintable(it.key())); break; }
                }
            }
            const auto again = chains::fromJson(chains::toJson(effects));
            good &= again.size() == effects.size();
            for (size_t i = 0; good && i < again.size(); ++i)
                for (size_t k = 0; k < again[i].params.size(); ++k) good &= std::abs(effectParams(again[i].type)[k].toNorm(again[i].params[k]) - effectParams(effects[i].type)[k].toNorm(effects[i].params[k])) < 1e-4f;
            ok &= good;
        }
        check(ok && count >= 10, "effect chains");
        Project p;
        const int track = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Voice")).id;
        std::vector<EffectSlot> many(20, chains::load(chains::list().front()).front());
        check(chains::apply(p, track, many, false) == 20 && chains::apply(p, track, many, false) == 12 && chains::apply(p, track, many, true) == 20, "a chain respects the room of a track");
        std::set<int> ids;
        for (const auto& e : p.track(track)->effects) ids.insert(e.uid);
        check(ids.size() == 20, "each effect of a chain has its id");
    }
    for (const auto t : nativeInstruments()) check(nativeProvides(t), presets::kindFor(t), instrumentParams(t), true);
    for (const auto t : nativeEffects()) check(nativeProvides(t), presets::kindFor(t), effectParams(t), false);
    fprintf(stderr, failures ? "SELFTEST FAILED (%d)\n" : "SELFTEST OK\n", failures);
    return failures;
}

} // namespace halfstar

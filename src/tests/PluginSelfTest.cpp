#include "PluginSelfTest.h"
#include "core/Arranging.h"
#include "core/Chains.h"
#include "audio/Fft.h"
#include "audio/EffectProbe.h"
#include "audio/Loudness.h"
#include "core/EffectGraph.h"
#include "core/NativePlugins.h"
#include "core/PluginManager.h"
#include "core/Presets.h"
#include "audio/AudioEngine.h"
#include "core/ParamHelp.h"
#include "vst/PluginHost.h"
#include "halfstar/kit/Convolver.h"

#include <QJsonObject>
#include <QHash>
#include <QDirIterator>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QThread>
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
        std::vector<EffectSlot> own { chains::load(chains::list().front()).front() };
        own[0].file = QCoreApplication::applicationFilePath();
        check(chains::fromJson(chains::toJson(own)).front().file == own[0].file, "a chain keeps the sound given to an effect");
        own[0].file += QStringLiteral(".gone");
        check(chains::fromJson(chains::toJson(own)).front().file.isEmpty(), "and does without it when it is gone");
        std::vector<EffectSlot> many(20, chains::load(chains::list().front()).front());
        check(chains::apply(p, track, many, false) == 20 && chains::apply(p, track, many, false) == 12 && chains::apply(p, track, many, true) == 20, "a chain respects the room of a track");
        std::set<int> ids;
        for (const auto& e : p.track(track)->effects) ids.insert(e.uid);
        check(ids.size() == 20, "each effect of a chain has its id");
    }
    for (const auto t : nativeInstruments()) check(nativeProvides(t), presets::kindFor(t), instrumentParams(t), true);
    for (const auto t : nativeEffects()) check(nativeProvides(t), presets::kindFor(t), effectParams(t), false);
    // Halfstar Drum: each model sounds like what it is called
    if (PluginManager::instance().hasFeature(QStringLiteral("instrument:Drum"))) {
        const auto verdict = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
        const auto type = instrumentForFeature(QStringLiteral("instrument:Drum"));
        const auto& infos = instrumentParams(type);
        struct Hit { int at, key; };
        const auto play = [&](const std::vector<std::pair<QString, float>>& set, const std::vector<Hit>& hits, double seconds) {
            std::vector<float> values = defaultValues(infos), out;
            for (const auto& [name, v] : set) for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == name) values[i] = v;
            QString err;
            auto plug = PluginHost::load(PluginManager::instance().nativeBundle(nativeProvides(type)), true, kRate, kBlock, &err);
            if (!plug) return out;
            sendParams(*plug, infos, values);
            for (int b = 0; b < int(seconds * kRate / kBlock); ++b) {
                std::vector<float> l(kBlock), r(kBlock);
                std::vector<NoteEvent> ev;
                for (const Hit& h : hits) if (h.at / kBlock == b) ev.push_back({ h.at % kBlock, true, h.key, 1.f, false, b + 1 });
                plug->process(l.data(), r.data(), kBlock, ev, TransportInfo { 120.0, 0.0, true });
                out.insert(out.end(), l.begin(), l.end());
            }
            return out;
        };
        const auto level = [](const std::vector<float>& x, double from, double to) { float m = 0; for (size_t i = size_t(from * kRate); i < size_t(to * kRate) && i < x.size(); ++i) m = std::max(m, std::abs(x[i])); return m; };
        // Where it goes up through zero, on average: the pitch of a note, the brightness of a noise
        const auto hertz = [](const std::vector<float>& x, double from, double to) {
            double first = -1, last = -1;
            int turns = -1;
            for (size_t i = size_t(from * kRate) + 1; i < size_t(to * kRate) && i < x.size(); ++i)
                if (x[i - 1] < 0 && x[i] >= 0) { last = double(i) - x[i] / (x[i] - x[i - 1]); if (first < 0) first = last; ++turns; }
            return turns > 0 ? turns * double(kRate) / (last - first) : 0.0;
        };
        const QString drum = QStringLiteral("Drum"), keys = QStringLiteral("Follow the keys"), length = QStringLiteral("Length"), tune = QStringLiteral("Tune");
        const auto of = [&](int model, double seconds = 1) { return play({ { drum, float(model) } }, { { 0, 60 } }, seconds); };
        const auto kick = of(0), snare = of(1), clap = of(2), closed = of(3), open = of(4), tom = of(6);
        fprintf(stderr, "     kick %.1f Hz, snare %.0f, clap %.0f, hi-hat %.0f, tom %.1f\n", hertz(kick, 0.25, 0.45), hertz(snare, 0.02, 0.1), hertz(clap, 0.02, 0.1), hertz(closed, 0, 0.04), hertz(tom, 0.2, 0.4));
        verdict(std::abs(hertz(kick, 0.25, 0.45) - 49) < 1 && hertz(kick, 0.0, 0.03) > 100, "Drum: a kick falls to its note");
        verdict(hertz(closed, 0, 0.04) > 6000 && hertz(snare, 0.02, 0.1) < hertz(closed, 0, 0.04) && hertz(clap, 0.02, 0.1) > 700 && hertz(clap, 0.02, 0.1) < 3500, "Drum: hi-hats are high, claps in the middle");
        verdict(level(closed, 0.15, 1) < 0.01f * level(closed, 0, 0.1) && level(open, 0.2, 0.3) > 0.03f * level(open, 0, 0.1), "Drum: a closed hi-hat is short, an open one rings");
        const auto inKey = play({ { drum, 0.f }, { keys, 1.f }, { length, 3.f } }, { { 0, 57 } }, 1);     // A under middle C
        verdict(std::abs(hertz(inKey, 0.3, 0.9) - 55) < 0.5, "Drum: a kick is played in key");
        const auto same = play({ { drum, 0.f } }, { { 0, 48 } }, 1);
        verdict(!same.empty() && same == kick, "Drum: any key plays the same drum, unless it follows them");
        const auto twice = play({ { drum, 4.f }, { length, 4.f } }, { { 0, 60 }, { 9600, 60 } }, 1), once = play({ { drum, 4.f }, { length, 4.f } }, { { 0, 60 } }, 1);
        double difference = 0, all = 0;      // after the second hit, the same as after the first: nothing is left of it
        for (size_t i = 960; i < 9600; ++i) { difference += std::pow(twice[9600 + i] - once[i], 2); all += std::pow(once[i], 2); }
        verdict(difference < all * 1e-4, "Drum: hit again, it starts again");
        float loudest = 0, quietest = 9;
        for (int m = 0; m < 10; ++m) { const float v = level(of(m), 0, 1); loudest = std::max(loudest, v); quietest = std::min(quietest, v); fprintf(stderr, "     %-14s %.2f\n", qPrintable(infos[0].choices[m]), double(v)); }
        verdict(loudest < 1.f && quietest > 0.2f, "Drum: no model is much louder than the others");
        std::vector<float> wave(256);
        verdict(native::picture(QStringLiteral("instrument:Drum"), 0, defaultValues(infos), wave) && std::abs(*std::max_element(wave.begin(), wave.end(), [](float a, float b) { return std::abs(a) < std::abs(b); })) > 0.9f && std::abs(wave[250]) < 0.1f, "Drum: the hit is drawn");
        Track t;
        t.type = type;
        t.name = QStringLiteral("Boom");
        t.params = defaultValues(infos);
        QStringList roles;
        for (const float m : { 0.f, 1.f, 2.f, 3.f, 4.f }) { t.params[0] = m; roles << arranging::drumRole(t); }
        fprintf(stderr, "     roles: %s\n", qPrintable(roles.join(QStringLiteral(", "))));
        verdict(!roles.contains(QString()) && QSet<QString>(roles.begin(), roles.end()).size() == 5, "Drum: grooves know which drum it is");
    }
    // Halfstar Granular: the place, the pitch and the speed do not depend on each other
    if (PluginManager::instance().hasFeature(QStringLiteral("instrument:Granular"))) {
        const auto verdict = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
        const auto type = instrumentForFeature(QStringLiteral("instrument:Granular"));
        const auto& infos = instrumentParams(type);
        // Two seconds: 500 Hz, then 2000 Hz
        std::vector<float> sound(size_t(2 * kRate));
        for (size_t i = 0; i < sound.size(); ++i) sound[i] = 0.3f * float(std::sin(2 * M_PI * (i < sound.size() / 2 ? 500 : 2000) * double(i) / kRate));
        const auto play = [&](const std::vector<std::pair<QString, float>>& set, int key, double seconds, bool withSound = true) {
            std::vector<float> values = defaultValues(infos), out;
            for (const auto& [name, v] : set) for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == name) values[i] = v;
            QString err;
            auto plug = PluginHost::load(PluginManager::instance().nativeBundle(nativeProvides(type)), true, kRate, kBlock, &err);
            if (!plug) return out;
            if (withSound) plug->setSound(sound.data(), sound.data(), int(sound.size()), kRate);
            sendParams(*plug, infos, values);
            for (int b = 0; b < int(seconds * kRate / kBlock); ++b) {
                std::vector<float> l(kBlock), r(kBlock);
                std::vector<NoteEvent> ev;
                if (!b) ev.push_back({ 0, true, key, 1.f, false, 1 });
                plug->process(l.data(), r.data(), kBlock, ev, TransportInfo { 120.0, 0.0, true });
                out.insert(out.end(), l.begin(), l.end());
            }
            return out;
        };
        const auto energy = [](const std::vector<float>& x, double from, double to, double hz) {   // Goertzel
            double c = 0, s = 0, all = 0;
            for (size_t i = size_t(from * kRate); i < size_t(to * kRate) && i < x.size(); ++i) { c += x[i] * std::cos(2 * M_PI * hz * double(i) / kRate); s += x[i] * std::sin(2 * M_PI * hz * double(i) / kRate); all += x[i] * x[i]; }
            return std::sqrt((c * c + s * s) / std::max(1e-12, all * (to - from) * kRate));     // 0.7: a pure tone
        };
        const auto share = [&](const std::vector<float>& x, double from, double to, double hz) { double sum = 0; for (double f = hz * 0.97; f <= hz * 1.03; f += hz * 0.002) sum = std::max(sum, energy(x, from, to, f)); return sum; };
        const QString place = QStringLiteral("Position"), speed = QStringLiteral("Speed"), spray = QStringLiteral("Spray");
        const auto low = play({ { place, 0.2f } }, 60, 1.5), high = play({ { place, 0.8f } }, 60, 1.5), up = play({ { place, 0.2f } }, 72, 1.5);
        verdict(!low.empty() && share(low, 0.3, 1.5, 500) > 4 * share(low, 0.3, 1.5, 2000) && share(high, 0.3, 1.5, 2000) > 4 * share(high, 0.3, 1.5, 500), "Granular: plays the place it is given");
        verdict(share(up, 0.3, 1.5, 1000) > 4 * share(up, 0.3, 1.5, 500), "Granular: an octave up is the same place, higher");
        const auto travel = play({ { place, 0.1f }, { speed, 0.5f }, { spray, 0.01f } }, 60, 3);
        verdict(share(travel, 0.3, 1.2, 500) > 4 * share(travel, 0.3, 1.2, 2000) && share(travel, 2.0, 2.9, 2000) > 4 * share(travel, 2.0, 2.9, 500), "Granular: goes through the sound at its own speed");
        verdict(play({}, 60, 1) == play({}, 60, 1), "Granular: the same at each export");
        const auto choir = play({}, 60, 1, false);
        verdict(!choir.empty() && *std::max_element(choir.begin(), choir.end()) > 0.05f, "Granular: heard before a sound is chosen");
    }
    // What the mixing helpers do to a sine on the left and silence on the right
    auto through = [&](const QString& effect, const std::vector<std::pair<QString, float>>& settings, double hz) {
        const auto t = effectForFeature(QStringLiteral("effect:") + effect);
        const auto& infos = effectParams(t);
        std::vector<float> values = defaultValues(infos), l(kBlock), r(kBlock);
        for (const auto& [name, v] : settings) for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == name) values[i] = v;
        std::array<std::vector<float>, 2> out;
        QString err;
        auto plug = PluginHost::load(PluginManager::instance().nativeBundle(nativeProvides(t)), false, kRate, kBlock, &err);
        if (!plug) return out;
        sendParams(*plug, infos, values);
        for (int b = 0; b < 750; ++b) {
            for (int i = 0; i < kBlock; ++i) { l[size_t(i)] = float(0.5 * std::sin((b * kBlock + i) * 2 * M_PI * hz / kRate)); r[size_t(i)] = 0; }
            plug->process(l.data(), r.data(), kBlock, {}, TransportInfo { 120.0, 0.0, true }, nullptr, nullptr);
            if (b < 100) continue;      // the settings are in place
            out[0].insert(out[0].end(), l.begin(), l.end());
            out[1].insert(out[1].end(), r.begin(), r.end());
        }
        return out;
    };
    auto level = [](const std::vector<float>& x) { double sum = 0; for (float v : x) sum += double(v) * v; return x.empty() ? 0.0 : std::sqrt(2 * sum / double(x.size())); };
    auto verdict = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    if (PluginManager::instance().hasFeature(QStringLiteral("effect:Utility"))) {
        const auto swapped = through(QStringLiteral("Utility"), { { QStringLiteral("Channels"), 4.f }, { QStringLiteral("Gain"), -6.f } }, 440);
        const auto mono = through(QStringLiteral("Utility"), { { QStringLiteral("Channels"), 1.f } }, 440);
        verdict(level(swapped[0]) < 1e-3 && std::abs(level(swapped[1]) - 0.25) < 0.005 && std::abs(level(mono[0]) - 0.25) < 0.005 && mono[0] == mono[1], "Utility swaps the sides, turns down and makes mono");
    }
    if (PluginManager::instance().hasFeature(QStringLiteral("effect:Doubler"))) {
        const auto copy = through(QStringLiteral("Doubler"), { { QStringLiteral("Voices"), 1.f }, { QStringLiteral("Detune"), 50.f }, { QStringLiteral("Drift"), 0.f }, { QStringLiteral("Mix"), 1.f } }, 1000);
        int turns = 0;
        for (size_t i = 1; i < copy[0].size(); ++i) turns += copy[0][i - 1] < 0 && copy[0][i] >= 0;
        const double hz = turns * double(kRate) / double(std::max<size_t>(1, copy[0].size()));
        fprintf(stderr, "     1000 Hz, 50 cents higher: %.0f Hz\n", hz);
        verdict(std::abs(hz - 1029.3) < 8, "Doubler sings as far out of tune as it is told");
    }
    // Wavetables: the right note, and nothing that folds back from above the sample rate
    if (PluginManager::instance().hasFeature(QStringLiteral("instrument:Wave"))) {
        const auto t = instrumentForFeature(QStringLiteral("instrument:Wave"));
        const auto& infos = instrumentParams(t);
        std::vector<float> values = defaultValues(infos);
        const auto set = [&](const char* name, float v) { for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == QLatin1String(name)) values[i] = v; };
        set("Position A", 0.667f);      // a saw
        set("Cutoff", 20000);
        set("Sustain", 1);
        set("Key follow", 0);
        const auto note = [&](int key) {
            std::vector<float> out;
            QString err;
            auto plug = PluginHost::load(PluginManager::instance().nativeBundle(nativeProvides(t)), true, kRate, kBlock, &err);
            if (!plug) return out;
            sendParams(*plug, infos, values);
            for (int b = 0; b < 600; ++b) {
                std::vector<float> l(kBlock), r(kBlock);
                std::vector<NoteEvent> ev;
                if (!b) ev.push_back({ 0, true, key, 0.8f, false, 1 });
                plug->process(l.data(), r.data(), kBlock, ev, TransportInfo { 120.0, 0.0, false }, nullptr, nullptr);
                if (b >= 80) out.insert(out.end(), l.begin(), l.end());
            }
            return out;
        };
        const auto spectrum = [](const std::vector<float>& x) {
            constexpr int size = 65536;
            std::vector<std::complex<float>> a(size);
            for (int i = 0; i < size && i < int(x.size()); ++i) a[size_t(i)] = x[size_t(i)] * float(0.5 - 0.5 * std::cos(2 * M_PI * i / size));
            fft(a);
            std::vector<double> power(size / 2);
            for (int i = 0; i < size / 2; ++i) power[size_t(i)] = std::norm(a[size_t(i)]);
            return power;
        };
        double worst = -200;
        bool tuned = true;
        for (const int key : { 45, 69, 93, 105 }) {
            const auto x = note(key);
            const double hz = 440 * std::pow(2.0, (key - 69) / 12.0), perBin = kRate / 65536.0;
            const auto power = spectrum(x);
            double on = 0, off = 0;
            for (size_t i = size_t(40 / perBin); i < power.size(); ++i) {
                const double h = double(i) * perBin / hz;
                (std::abs(h - std::round(h)) * hz < 6 * perBin + 1 ? on : off) += power[i];
            }
            worst = std::max(worst, 10 * std::log10(off / std::max(on, 1e-12) + 1e-12));
            const size_t first = size_t(std::lround(hz / perBin));
            double around = 0;
            for (size_t i = first - 3; i <= first + 3; ++i) around = std::max(around, power[i]);
            tuned &= around > 0.2 * *std::max_element(power.begin(), power.end());
        }
        fprintf(stderr, "     what is not in the note: %.0f dB\n", worst);
        verdict(tuned && worst < -50, "Wave plays the right notes, clean up to the top");
        std::vector<float> cycle(64);
        verdict(native::picture(nativeProvides(t), 0, values, cycle) && *std::max_element(cycle.begin(), cycle.end()) > 0.4f && !native::picture(QStringLiteral("instrument:FM"), 0, values, cycle), "a plugin draws its waves, or says that it has none");
    }
    // A sawtooth that a voice makes speak: only the frequencies of the voice are left
    if (PluginManager::instance().hasFeature(QStringLiteral("effect:Vocoder"))) {
        const auto t = effectForFeature(QStringLiteral("effect:Vocoder"));
        const auto& infos = effectParams(t);
        std::vector<float> values = defaultValues(infos);
        values[size_t(sidechainParam(t))] = 1;
        QString err;
        auto plug = PluginHost::load(PluginManager::instance().nativeBundle(nativeProvides(t)), false, kRate, kBlock, &err);
        double low = 0, high = 0, silent = 0;
        if (plug) {
            sendParams(*plug, infos, values);
            dsp::Biquad below, above;
            below.set(dsp::Biquad::LowPass, kRate, 600, 0.7f);
            above.set(dsp::Biquad::HighPass, kRate, 1800, 0.7f);
            std::vector<float> l(kBlock), r(kBlock), v(kBlock);
            for (int b = 0; b < 1500; ++b) {
                for (int i = 0; i < kBlock; ++i) {
                    const int at = b * kBlock + i;
                    l[size_t(i)] = r[size_t(i)] = float(0.3 * (2 * std::fmod(at * 110.0 / kRate, 1.0) - 1));
                    v[size_t(i)] = b < 750 ? float(0.4 * std::sin(at * 2 * M_PI * 330 / kRate)) : 0.f;
                }
                plug->process(l.data(), r.data(), kBlock, {}, TransportInfo { 120.0, 0.0, true }, v.data(), v.data());
                for (const float x : l) {
                    const float a = below.process(x), c = above.process(x);
                    if (b > 200 && b < 750) { low += a * a; high += c * c; }
                    if (b > 1300) silent += x * x;
                }
            }
        }
        verdict(plug && low > 20 * high && low > 1 && silent < 1e-4 * low, "Vocoder: the sound takes the shape of the voice, and stops with it");
    }
    // Convolution in blocks of several sizes gives what the definition gives
    {
        dsp::Rng rng;
        double wrong = 0, all = 0;
        for (const int length : { 1, 64, 65, 2048, 2100, 7000 }) {
            constexpr int size = 12000;
            std::array<std::vector<float>, 2> h, x, y;
            for (size_t c = 0; c < 2; ++c) {
                h[c].resize(size_t(length));
                x[c].resize(size);
                y[c].resize(size);
                for (float& v : h[c]) v = rng.next();
                for (float& v : x[c]) v = rng.next();
            }
            const dsp::Impulse room(h[0].data(), h[1].data(), length), same(h[0].data(), h[1].data(), length);
            dsp::Convolver conv;
            conv.start(&room);
            conv.prepare(7000);
            for (int at = 0, n = 1; at < size; at += n, n = 1 + (n * 7 + 5) % 300) {
                n = std::min(n, size - at);
                if (at > size / 2) conv.change(&same);        // by one that sounds the same: nothing is heard
                conv.process(&x[0][size_t(at)], &x[1][size_t(at)], &y[0][size_t(at)], &y[1][size_t(at)], n);
            }
            for (size_t c = 0; c < 2; ++c)
                for (int i = 0; i < size; i += 13) {
                    double sum = 0;
                    for (int k = 0; k < length && k <= i; ++k) sum += double(h[c][size_t(k)]) * x[c][size_t(i - k)];
                    wrong += (sum - y[c][size_t(i)]) * (sum - y[c][size_t(i)]);
                    all += sum * sum;
                }
        }
        verdict(wrong < 1e-10 * all, "convolution: exact, without latency, also while the response is replaced");
    }
    if (PluginManager::instance().hasFeature(QStringLiteral("effect:Rooms"))) {
        const auto t = effectForFeature(QStringLiteral("effect:Rooms"));
        const auto& infos = effectParams(t);
        const auto number = [&](const char* name) { for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == QLatin1String(name)) return i; return size_t(0); };
        QString err;
        // The place, what goes in and what is turned at each block
        const auto play = [&](float place, double seconds, bool offline, const std::function<float(int)>& in, const std::function<void(std::vector<float>&, int)>& turn) {
            std::vector<float> out, values = defaultValues(infos);
            values[number("Place")] = place;
            values[number("Mix")] = 1;
            auto plug = PluginHost::load(PluginManager::instance().nativeBundle(nativeProvides(t)), false, kRate, kBlock, &err);
            if (!plug) return out;
            std::vector<float> l(kBlock), r(kBlock);
            for (int b = 0; b < int(seconds * kRate / kBlock); ++b) {
                if (turn) turn(values, b);
                sendParams(*plug, infos, values);
                for (int i = 0; i < kBlock; ++i) l[size_t(i)] = r[size_t(i)] = in(b * kBlock + i);
                plug->process(l.data(), r.data(), kBlock, {}, TransportInfo { 120.0, 0.0, true, offline });
                out.insert(out.end(), l.begin(), l.end());
                if (!offline) QThread::usleep(200);       // the responses are computed meanwhile
            }
            return out;
        };
        const auto clap = [](int i) { return i == 0 ? 1.f : 0.f; };
        // Time to lose 30 dB, from the energy that is left (Schroeder), twice
        const auto dies = [&](const std::vector<float>& x) {
            double all = 0, left = 0;
            for (const float v : x) all += double(v) * v;
            size_t from = x.size(), to = x.size();
            for (size_t i = x.size(); i-- > 0;) { left += double(x[i]) * x[i]; if (left < all * std::pow(10, -3.5)) to = i; if (left < all * std::pow(10, -0.5)) from = i; }
            return 2.0 * double(to - from) / kRate;
        };
        const double booth = dies(play(0, 1, true, clap, {})), hall = dies(play(7, 5, true, clap, {})), church = dies(play(8, 8, true, clap, {}));
        fprintf(stderr, "     booth %.2f s, hall %.2f s, church %.2f s\n", booth, hall, church);
        verdict(booth > 0.1 && booth < 0.25 && hall > 1.6 && hall < 2.4 && church > 3.6 && church < 5, "Rooms: each place lasts as long as it should");
        const auto hum = [](int i) { return float(0.3 * std::sin(i * 2 * M_PI * 150 / kRate)); };
        const auto wander = [&](std::vector<float>& v, int b) { v[number("Decay")] = float(1 + 0.6 * std::sin(b * 0.05)); v[number("Size")] = float(1 + 0.4 * std::sin(b * 0.031)); };
        verdict(play(4, 1.5, true, hum, wander) == play(4, 1.5, true, hum, wander), "Rooms: an export is the same each time, also when the place changes");
        // A click has high notes, which a low hum has not
        const auto roughness = [](const std::vector<float>& x) { double most = 0; for (size_t i = size_t(kRate / 2); i + 1 < x.size(); ++i) most = std::max(most, std::abs(double(x[i + 1]) - 2.0 * double(x[i]) + double(x[i - 1]))); return most; };
        const auto still = play(4, 2, false, hum, {}), moved = play(4, 2, false, hum, wander);
        fprintf(stderr, "     roughness %.5f, moving %.5f\n", roughness(still), roughness(moved));
        verdict(still != moved && roughness(moved) < 4 * roughness(still) + 1e-4, "Rooms: a place that changes while it is heard does not click");
        // A sound of one's own: what comes in is heard again as many times as it has peaks, as loud
        {
            auto plug = PluginHost::load(PluginManager::instance().nativeBundle(nativeProvides(t)), false, kRate, kBlock, &err);
            std::vector<float> own(30000, 0.f), values = defaultValues(infos), out;
            own[700] = 0.8f;            // the silence before it does not count
            own[700 + 4800] = 0.4f;
            own[700 + 24000] = -0.2f;
            const auto run = [&](int blocks) {
                out.clear();
                std::vector<float> l(kBlock), r(kBlock);
                for (int b = 0; b < blocks; ++b) {
                    for (int i = 0; i < kBlock; ++i) l[size_t(i)] = r[size_t(i)] = b == 0 && i == 0 ? 1.f : 0.f;
                    plug->process(l.data(), r.data(), kBlock, {}, TransportInfo { 120.0, 0.0, true, true });
                    out.insert(out.end(), l.begin(), l.end());
                }
            };
            bool ok = false;
            if (plug) {
                values[number("Place")] = float(infos[number("Place")].choices.indexOf(QStringLiteral("Your own")));
                values[number("Mix")] = 1;
                values[number("Low cut")] = 20;
                values[number("High cut")] = 20000;
                sendParams(*plug, infos, values);
                run(20);
                const bool dry = std::abs(out[0]) > 0.4f;       // no file: the sound as it is
                plug->setSound(own.data(), own.data(), int(own.size()), kRate);
                plug->reset();
                run(200);
                const auto peak = [&](int at) { float most = 0; for (int i = std::max(0, at - 2); i <= at + 2; ++i) if (std::abs(out[size_t(i)]) > std::abs(most)) most = out[size_t(i)]; return most; };
                fprintf(stderr, "     own: %.3f %.3f %.3f %.3f, dry %d\n", double(peak(0)), double(peak(4800)), double(peak(24000)), double(peak(12000)), int(dry));
                ok = dry && peak(0) > 0.3f && std::abs(peak(4800) / peak(0) - 0.5f) < 0.06f && std::abs(peak(24000) / peak(0) + 0.25f) < 0.06f && std::abs(peak(12000)) < 0.01f;
            }
            verdict(ok, "Rooms: an impulse response from a file");
        }
        std::vector<float> level(50), length(1);
        verdict(native::picture(nativeProvides(t), 0, defaultValues(infos), level) && native::picture(nativeProvides(t), 1, defaultValues(infos), length) && level[2] > 0.6f && level[45] < 0.25f && length[0] > 0.03f && length[0] < 0.12f, "Rooms draws how its sound dies");
    }
    // Two plugins with one name: the second would be left out without a word
    {
        QHash<QString, QString> names;
        bool alone = true;
        QDirIterator it(PluginManager::appPluginsDir(), { QStringLiteral("*.hsplugin") }, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            if (path.contains(QStringLiteral("/Content/")) && !path.contains(QStringLiteral("/Plugins/Content/"))) continue;
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly)) continue;
            const QString name = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("Name")).toString();
            if (names.contains(name)) fprintf(stderr, "     %s and %s have the same name\n", qPrintable(names[name]), qPrintable(path));
            alone &= !names.contains(name);
            names[name] = path;
        }
        verdict(names.size() > 20 && alone, "every plugin has a name of its own");
    }
    // The organ and the electric pianos
    {
        struct Hit { double at; bool on; int key; float velocity; };
        const auto play = [&](const char* feature, std::initializer_list<std::pair<const char*, float>> set, const std::vector<Hit>& hits, double seconds) {
            std::vector<float> out, l(kBlock), r(kBlock);
            const auto& infos = instrumentParams(instrumentForFeature(QLatin1String(feature)));
            std::vector<float> values = defaultValues(infos);
            for (const auto& [name, v] : set) for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == QLatin1String(name)) values[i] = v;
            QString err;
            auto plug = PluginHost::load(PluginManager::instance().nativeBundle(QLatin1String(feature)), true, kRate, kBlock, &err);
            if (!plug) return out;
            sendParams(*plug, infos, values);
            for (int b = 0; b < int(seconds * kRate / kBlock); ++b) {
                std::fill(l.begin(), l.end(), 0.f);
                std::fill(r.begin(), r.end(), 0.f);
                std::vector<NoteEvent> ev;
                for (const Hit& h : hits) if (const int at = int(h.at * kRate); at / kBlock == b) ev.push_back({ at % kBlock, h.on, h.key, h.velocity, false, h.key });
                plug->process(l.data(), r.data(), kBlock, ev, TransportInfo { 120.0, 0.0, true });
                out.insert(out.end(), l.begin(), l.end());
            }
            return out;
        };
        const auto tone = [](const std::vector<float>& x, double from, double seconds, double hz) { double c = 0, s = 0; const size_t a = size_t(from * kRate), n = size_t(seconds * kRate); for (size_t i = 0; i < n && a + i < x.size(); ++i) { const double w = 0.5 - 0.5 * std::cos(2 * M_PI * double(i) / double(n)), t = 2 * M_PI * hz * double(i) / kRate; c += w * x[a + i] * std::cos(t); s += w * x[a + i] * std::sin(t); } return 10 * std::log10((c * c + s * s) / double(n) / double(n) * 16 + 1e-20); };
        const auto most = [](const std::vector<float>& x, double from) { float m = 0; for (size_t i = size_t(from * kRate); i < x.size(); ++i) m = std::max(m, std::abs(x[i])); return m; };
        const double c = 440 * std::exp2(-9 / 12.0);
        if (PluginManager::instance().hasFeature(QStringLiteral("instrument:Organ"))) {
            const auto x = play("instrument:Organ", { { "16'", 8 }, { "5 1/3'", 0 }, { "8'", 4 }, { "4'", 0 }, { "Percussion", 0 }, { "Leakage", 0 }, { "Vibrato", 0 }, { "Drive", 0 } }, { { 0, true, 60, 0.8f }, { 1.5, false, 60, 0 } }, 2.2);
            verdict(std::abs(tone(x, 0.4, 1, c / 2) - tone(x, 0.4, 1, c) - 12) < 0.7 && tone(x, 0.4, 1, c * 2) < tone(x, 0.4, 1, c) - 30 && most(x, 1.8) < 1e-4f, "Organ: a drawbar is three decibels a step, and nothing is left when the key is up");
            const auto y = play("instrument:Organ", { { "16'", 0 }, { "5 1/3'", 0 }, { "8'", 0 }, { "Percussion", 1 }, { "Vibrato", 0 }, { "Leakage", 0 } }, { { 0, true, 60, 1 }, { 1, true, 64, 1 }, { 1.4, false, 60, 0 }, { 1.4, false, 64, 0 }, { 1.7, true, 60, 1 } }, 2.2);
            verdict(tone(y, 0, 0.15, 2 * c) > -35 && tone(y, 1, 0.15, 2 * c * std::exp2(4 / 12.0)) < tone(y, 0, 0.15, 2 * c) - 25 && std::abs(tone(y, 1.7, 0.15, 2 * c) - tone(y, 0, 0.15, 2 * c)) < 2, "Organ: only the first key of a chord is struck");
        } else verdict(false, "Organ is there");
        if (PluginManager::instance().hasFeature(QStringLiteral("instrument:Keys"))) {
            bool tuned = true, barks = true;
            for (int piano = 0; piano < 3; ++piano) {
                const auto soft = play("instrument:Keys", { { "Piano", float(piano) }, { "Depth", 0 } }, { { 0, true, 60, 0.2f }, { 2, false, 60, 0 } }, 3);
                const auto hard = play("instrument:Keys", { { "Piano", float(piano) }, { "Depth", 0 } }, { { 0, true, 60, 1.f }, { 2, false, 60, 0 } }, 3);
                tuned &= tone(hard, 0.1, 1, c) > tone(hard, 0.1, 1, c * std::exp2(12 / 1200.0)) + 1 && tone(hard, 0.1, 1, c) > tone(hard, 0.1, 1, c * std::exp2(-12 / 1200.0)) + 1 && most(hard, 2.7) < 2e-3f && most(hard, 0) < 1.f;
                if (piano < 2) barks &= tone(hard, 0.1, 0.5, 2 * c) - tone(hard, 0.1, 0.5, c) > tone(soft, 0.1, 0.5, 2 * c) - tone(soft, 0.1, 0.5, c) + 6;
            }
            verdict(tuned, "Keys: three pianos in tune, that stop when the key is up");
            verdict(barks, "Keys: hit harder, it is not only louder");
        } else verdict(false, "Keys is there");
        // The guitars: in tune, struck one string after the other, muted, and tied notes
        if (PluginManager::instance().hasFeature(QStringLiteral("instrument:Guitar"))) {
            bool tuned = true;
            for (int guitar = 0; guitar < 4; ++guitar) for (const int key : { 40, 60, 76 }) {
                const double hz = 440 * std::exp2((key - 69) / 12.0);
                const auto x = play("instrument:Guitar", { { "Guitar", float(guitar) }, { "Vibrato", 0 } }, { { 0, true, key, 0.9f }, { 2, false, key, 0 } }, 3);
                tuned &= tone(x, 0.1, 1.2, hz) > tone(x, 0.1, 1.2, hz * std::exp2(8 / 1200.0)) + 0.5 && tone(x, 0.1, 1.2, hz) > tone(x, 0.1, 1.2, hz * std::exp2(-8 / 1200.0)) + 0.5 && most(x, 2.8) < 1e-3f && most(x, 0) > 0.1f && most(x, 0) < 1.f;
            }
            verdict(tuned, "Guitar: four guitars in tune, that stop when the key is up");
            // Low and high string of a chord: which one comes first
            const double low = 440 * std::exp2(-24 / 12.0), high = 440 * std::exp2(8 / 12.0);
            const std::vector<Hit> chord { { 0, true, 77, 0.9f }, { 0, true, 45, 0.9f }, { 0, true, 64, 0.9f }, { 0, true, 69, 0.9f }, { 0.5, false, 45, 0 }, { 0.5, false, 64, 0 }, { 0.5, false, 69, 0 }, { 0.5, false, 77, 0 },
                                           { 1, true, 45, 0.9f }, { 1, true, 64, 0.9f }, { 1, true, 69, 0.9f }, { 1, true, 77, 0.9f } };
            const auto x = play("instrument:Guitar", { { "Strum", 60 }, { "Way", 2 }, { "Vibrato", 0 } }, chord, 2);
            verdict(tone(x, 0, 0.1, low) > tone(x, 0, 0.1, high) + 15 && tone(x, 1, 0.1, high) > tone(x, 1, 0.1, low) + 15 && tone(x, 1.4, 0.3, low) > -50, "Guitar: a chord goes down the strings, then up");
            const auto open = play("instrument:Guitar", {}, { { 0, true, 45, 0.9f } }, 1), palm = play("instrument:Guitar", { { "Palm", 1 } }, { { 0, true, 45, 0.9f } }, 1);
            verdict(most(palm, 0) > most(open, 0) * 0.5f && most(palm, 0.5) < most(open, 0.5) * 0.05f, "Guitar: the palm of the hand stops the strings");
            const auto tied = play("instrument:Guitar", { { "Play", 1 }, { "Vibrato", 0 } }, { { 0, true, 60, 0.9f }, { 0.6, true, 64, 0.9f }, { 1.2, false, 64, 0 }, { 1.8, false, 60, 0 } }, 3);
            const double e = c * std::exp2(4 / 12.0);
            verdict(tone(tied, 0.8, 0.3, e) > tone(tied, 0.8, 0.3, c) + 30 && tone(tied, 1.4, 0.3, c) > tone(tied, 1.4, 0.3, e) + 30 && most(tied, 2.6) < 1e-3f, "Guitar: a tied note is hammered on the string, and pulled off it");
        } else verdict(false, "Guitar is there");
    }
    // Whatever is turned while a note is held, it ends when the key is let go
    for (const InstrumentType t : nativeInstruments()) {
        const auto& infos = instrumentParams(t);
        QString err;
        auto plug = PluginHost::load(PluginManager::instance().nativeBundle(nativeProvides(t)), true, kRate, kBlock, &err);
        if (!plug || infos.empty()) continue;
        const std::vector<float> usual = defaultValues(infos);
        std::vector<float> l(kBlock), r(kBlock);
        QStringList stuck;
        const auto run = [&](std::vector<NoteEvent> ev, int blocks) {
            float most = 0;
            for (int b = 0; b < blocks; ++b) {
                std::fill(l.begin(), l.end(), 0.f);
                std::fill(r.begin(), r.end(), 0.f);
                plug->process(l.data(), r.data(), kBlock, ev, TransportInfo { 120.0, 0.0, false });
                ev.clear();
                most = 0;
                for (int i = 0; i < kBlock; ++i) most = std::max(most, std::abs(l[size_t(i)]));
            }
            return most;
        };
        for (size_t i = 0; i < infos.size(); ++i)
            for (const float to : { infos[i].min, infos[i].max }) {
                if (to == usual[i]) continue;
                std::vector<float> turned = usual;
                turned[i] = to;
                // Turned while two keys are down, turned back once one of them is up; and the other way round
                for (const bool first : { false, true }) {
                    sendParams(*plug, infos, first ? turned : usual);
                    run({ { 0, true, 60, 0.9f, false, 1 }, { 40, true, 67, 0.9f, false, 2 } }, 8);
                    sendParams(*plug, infos, first ? usual : turned);
                    run({ { 0, false, 60, 0.f, false, 1 } }, 4);
                    run({ { 0, true, 64, 0.9f, false, 3 } }, 4);
                    sendParams(*plug, infos, first ? turned : usual);
                    run({ { 0, false, 67, 0.f, false, 2 } }, 4);
                    run({ { 0, false, 64, 0.f, false, 3 } }, 4);
                    sendParams(*plug, infos, usual);
                    if (run({}, int((infos[i].unit == QStringLiteral("s") ? 8 + 3 * infos[i].max : 8) * kRate / kBlock)) > 2e-3f) { stuck << infos[i].name; plug->reset(); }
                }
            }
        stuck.removeDuplicates();
        if (!stuck.isEmpty()) fprintf(stderr, "     %s never ends after: %s\n", qPrintable(nativeProvides(t)), qPrintable(stuck.join(QStringLiteral(", "))));
        verdict(stuck.isEmpty(), qPrintable(nativeProvides(t) + QStringLiteral(": no note stays, whatever is turned while it sounds")));
    }
    // Every knob of ours says what it does, to somebody who has never seen one
    {
        QStringList silent;
        for (const auto& d : PluginManager::instance().plugins()) {
            if (!d.builtIn) continue;
            for (const QString& feature : d.provides) {
                if (!feature.startsWith(QStringLiteral("effect:")) && !feature.startsWith(QStringLiteral("instrument:"))) continue;
                const auto& infos = feature.startsWith(QStringLiteral("effect:")) ? effectParams(effectForFeature(feature)) : instrumentParams(instrumentForFeature(feature));
                for (const auto& i : infos) if (paramHelp(i.name, i.group).isEmpty()) silent << feature.section(QLatin1Char(':'), 1) + QStringLiteral(" / ") + i.group + QStringLiteral(" / ") + i.name;
            }
        }
        for (const QString& s : silent) fprintf(stderr, "     no help: %s\n", qPrintable(s));
        verdict(silent.isEmpty(), "every knob has an explanation");
    }
    // Effects that work on the spectrum: late by what they say, and only what they should take is gone
    {
        const auto play = [&](const char* feature, std::initializer_list<std::pair<const char*, float>> set, const std::function<float(int)>& in, double seconds, int* late) {
            std::vector<float> out, l(kBlock), r(kBlock);
            const auto t = effectForFeature(QLatin1String(feature));
            const auto& infos = effectParams(t);
            std::vector<float> values = defaultValues(infos);
            for (const auto& [name, v] : set) for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == QLatin1String(name)) values[i] = v;
            QString err;
            auto plug = PluginHost::load(PluginManager::instance().nativeBundle(nativeProvides(t)), false, kRate, kBlock, &err);
            if (!plug) return out;
            *late = plug->latency();
            sendParams(*plug, infos, values);
            for (int b = 0; b < int(seconds * kRate / kBlock); ++b) {
                for (int i = 0; i < kBlock; ++i) { l[size_t(i)] = in(b * kBlock + i); r[size_t(i)] = l[size_t(i)] * 0.5f; }
                plug->process(l.data(), r.data(), kBlock, {}, TransportInfo { 120.0, b * kBlock / double(kRate) * 2, true });
                out.insert(out.end(), l.begin(), l.end());
            }
            return out;
        };
        const auto level = [](const std::vector<float>& x, double from, double to) { double s = 0; const size_t a = size_t(from * kRate), b = std::min(x.size(), size_t(to * kRate)); for (size_t i = a; i < b; ++i) s += double(x[i]) * x[i]; return 10 * std::log10(s / double(std::max<size_t>(1, b - a)) + 1e-20); };
        std::vector<float> hiss(size_t(kRate * 7));
        dsp::Rng rng;
        for (float& v : hiss) v = rng.next() * 0.01f;
        // Words of half a second, over a steady noise
        const auto voice = [](int i) { const double t = i / double(kRate), in = std::fmod(t, 1.0); return t < 1 || in > 0.5 ? 0.f : float(0.2 * std::min({ 1.0, in * 50, (0.5 - in) * 50 }) * (std::sin(t * 2 * M_PI * 220) + 0.5 * std::sin(t * 2 * M_PI * 660))); };
        const auto both = [&](int i) { return voice(i) + hiss[size_t(i) % hiss.size()]; };
        if (PluginManager::instance().hasFeature(QStringLiteral("effect:Denoise"))) {
            int late = 0;
            const auto off = play("effect:Denoise", { { "Reduction", 0.f } }, both, 6, &late);
            double wrong = 0;
            for (size_t i = size_t(late); i < off.size(); ++i) wrong = std::max(wrong, std::abs(double(off[i]) - both(int(i) - late)));
            verdict(late > 0 && wrong < 1e-5, "Denoise: at 0 the sound is untouched, late by what it says");
            const auto on = play("effect:Denoise", { { "Reduction", 20.f } }, both, 6, &late);
            const double shift = double(late) / kRate, silence = level(off, 4.65 + shift, 4.9 + shift) - level(on, 4.65 + shift, 4.9 + shift), word = level(on, 4.1 + shift, 4.4 + shift) - level(off, 4.1 + shift, 4.4 + shift);
            fprintf(stderr, "     between the words -%.1f dB, in the words %.2f dB\n", silence, word);
            verdict(silence > 14 && std::abs(word) < 0.5, "Denoise: the noise goes away between the words, the voice stays");
        } else verdict(false, "Denoise is there");
        if (PluginManager::instance().hasFeature(QStringLiteral("effect:Smooth"))) {
            int late = 0;
            // Noise with a whistle at 3 kHz
            const auto whistle = [&](int i) { return hiss[size_t(i) % hiss.size()] + 0.05f * float(std::sin(i * 2 * M_PI * 3000 / kRate)); };
            const auto plain = [&](int i) { return hiss[size_t(i) % hiss.size()]; };
            const auto before = play("effect:Smooth", { { "Amount", 0.f } }, whistle, 3, &late), after = play("effect:Smooth", { { "Amount", 1.f } }, whistle, 3, &late), calm = play("effect:Smooth", { { "Amount", 1.f } }, plain, 3, &late), was = play("effect:Smooth", { { "Amount", 0.f } }, plain, 3, &late);
            fprintf(stderr, "     whistle %.1f dB, noise alone %.2f dB\n", level(after, 1, 3) - level(before, 1, 3), level(calm, 1, 3) - level(was, 1, 3));
            verdict(level(after, 1, 3) - level(before, 1, 3) < -7 && std::abs(level(calm, 1, 3) - level(was, 1, 3)) < 0.5, "Smooth: what stands out is lowered, an even sound is left alone");
        } else verdict(false, "Smooth is there");
        // Echoes on time, that do not explode; a tail that climbs and still dies
        if (PluginManager::instance().hasFeature(QStringLiteral("effect:Echo"))) {
            int late = 0;
            const auto clap = [](int i) { return i == 0 ? 0.5f : 0.f; };
            const auto x = play("effect:Echo", { { "Left", 5.f }, { "Machine", 2.f }, { "Low cut", 20.f }, { "High cut", 20000.f }, { "Mix", 1.f } }, clap, 1.5, &late);
            bool there = !x.empty();
            for (int k = 1; there && k <= 3; ++k) {        // an eighth at 120: a quarter of a second
                const int at = int(kRate / 4) * k;
                int best = 0;
                for (int i = at - 2000; i < at + 2000; ++i) if (std::abs(x[size_t(i)]) > std::abs(x[size_t(best)]) || best == 0) best = i;
                there = std::abs(best - at) <= 2 && std::abs(x[size_t(best)]) > 0.05f && level(x, (at - 4000) / double(kRate), (at - 2500) / double(kRate)) < level(x, (at - 100) / double(kRate), (at + 1400) / double(kRate)) - 20;
            }
            verdict(there, "Echo: each echo on its beat");
            bool calm = true;
            for (const float machine : { 0.f, 1.f, 2.f }) {
                const auto y = play("effect:Echo", { { "Left", 2.f }, { "Feedback", 1.1f }, { "Machine", machine }, { "Age", 1.f }, { "Cloud", 1.f } }, [](int i) { return i < kRate ? 0.5f * float(std::sin(i * 0.03)) : 0.f; }, 12, &late);
                for (const float v : y) calm &= std::isfinite(v) && std::abs(v) < 2.5f;
            }
            verdict(calm, "Echo: more than 100 % of feedback stays under control");
        } else verdict(false, "Echo is there");
        if (PluginManager::instance().hasFeature(QStringLiteral("effect:Shimmer"))) {
            int late = 0;
            const auto pluck = [](int i) { return i < kRate ? 0.3f * float(std::sin(i * 2 * M_PI * 220 / kRate)) : 0.f; };
            const auto at = [](const std::vector<float>& x, double hz) { double c = 0, s = 0; const size_t a = size_t(1.5 * kRate), n = size_t(2 * kRate); for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos(2 * M_PI * double(i) / double(n)), t = 2 * M_PI * hz * double(i) / kRate; c += w * x[a + i] * std::cos(t); s += w * x[a + i] * std::sin(t); } return 10 * std::log10(c * c + s * s + 1e-20); };
            const auto plain = play("effect:Shimmer", { { "Shimmer", 0.f }, { "Mix", 1.f }, { "Motion", 0.f } }, pluck, 4, &late), high = play("effect:Shimmer", { { "Shimmer", 0.6f }, { "Mix", 1.f }, { "Motion", 0.f } }, pluck, 4, &late);
            // Against the note that was played, two seconds after it
            const double before = at(plain, 440) - at(plain, 220), after = at(high, 440) - at(high, 220), again = at(high, 880) - at(plain, 880);
            fprintf(stderr, "     the octave against the note: %.0f dB, then %.0f dB; two octaves up: %.0f dB more\n", before, after, again);
            verdict(after > before + 30 && after > -3 && again > 15, "Shimmer: the tail climbs octave by octave");
            bool dies = true;
            for (const float amount : { 0.4f, 0.7f, 1.f }) {
                const auto y = play("effect:Shimmer", { { "Shimmer", amount }, { "Pitch", 4.f }, { "Decay", 6.f }, { "Mix", 1.f }, { "Low cut", 20.f } }, [&](int i) { return i < kRate ? hiss[size_t(i)] * 20 + 0.1f : 0.f; }, 14, &late);
                dies &= level(y, 12, 14) < level(y, 1, 2) - 30;
            }
            verdict(dies, "Shimmer: it always dies, whatever is turned");
        } else verdict(false, "Shimmer is there");
        // A vowel: its notes move without its mouth, its mouth without its notes
        if (PluginManager::instance().hasFeature(QStringLiteral("effect:Singer"))) {
            int late = 0;
            dsp::Biquad mouth[2];
            double turn = 0;
            float cord = 0;
            std::vector<float> vowel(size_t(kRate * 3));
            mouth[0].set(dsp::Biquad::BandPass, kRate, 700, 7);
            mouth[1].set(dsp::Biquad::BandPass, kRate, 1500, 9);
            for (float& v : vowel) {        // 150 Hz
                turn += 150.0 / kRate;
                float x = 0;
                if (turn >= 1) { turn -= 1; x = 20; }
                cord += (x - cord) * 0.15f;
                v = 0.8f * (mouth[0].process(cord) + 0.5f * mouth[1].process(cord));
            }
            const auto in = [&](int i) { return vowel[size_t(i) % vowel.size()]; };
            const auto tone = [](const std::vector<float>& x, double hz) { double c = 0, s = 0; const size_t a = size_t(kRate), n = size_t(1.5 * kRate); for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos(2 * M_PI * double(i) / double(n)), t = 2 * M_PI * hz * double(i) / kRate; c += w * x[a + i] * std::cos(t); s += w * x[a + i] * std::sin(t); } return 10 * std::log10((c * c + s * s) / double(n) / double(n) * 16 + 1e-20); };
            const auto strongest = [&](const std::vector<float>& x, double note) { int best = 1; for (int h = 1; h * note < 2500; ++h) if (tone(x, h * note) > tone(x, best * note)) best = h; return best * note; };
            const auto same = play("effect:Singer", {}, in, 2.8, &late);
            double wrong = 0, all = 1e-9;
            for (size_t i = size_t(kRate); i < same.size(); ++i) { const double want = in(int(i) - late) * 0.75; wrong += (same[i] - want) * (same[i] - want); all += want * want; }     // both sides together: 1 and 0.5
            verdict(late > 0 && wrong < all * 0.001, "Singer: untouched, it is the voice that came in");
            const auto half = play("effect:Singer", { { "Mix", 0.5f } }, in, 2.8, &late);
            wrong = 0;
            for (size_t i = size_t(kRate); i < half.size(); ++i) { const double want = in(int(i) - late) * 0.875; wrong += (half[i] - want) * (half[i] - want); }
            verdict(wrong < all * 0.001, "Singer: the voice that came in and the new one are at the same time");
            const double fifth = 150 * std::exp2(7 / 12.0), fourth = std::exp2(5 / 12.0);
            const auto higher = play("effect:Singer", { { "Pitch", 7.f } }, in, 2.8, &late), smaller = play("effect:Singer", { { "Formant", 5.f } }, in, 2.8, &late);
            fprintf(stderr, "     a fifth higher: the mouth at %.0f Hz; a smaller mouth: at %.0f Hz\n", strongest(higher, fifth), strongest(smaller, 150));
            verdict(tone(higher, fifth * 3) > tone(higher, 600) + 25 && std::abs(strongest(higher, fifth) - 700) < 150, "Singer: higher, with the same mouth");
            verdict(tone(smaller, 900) > tone(smaller, 975) + 40 && std::abs(strongest(smaller, 150) - 700 * fourth) < 150, "Singer: a smaller mouth, on the same notes");
            // A voice that jumps, stops and breaks: it always comes to the end of its work
            double glide = 0;
            dsp::Rng rng;
            const auto broken = [&](int i) {
                const double t = double(i) / kRate;
                glide += (std::fmod(t, 0.7) < 0.35 ? 110 : 330) * std::exp2(1.5 * std::sin(t * 7)) / kRate;
                const float x = std::fmod(t, 0.46) < 0.23 ? 0.4f * std::sin(float(2 * M_PI * (glide - std::floor(glide)))) : 0.f;
                return int(t) % 3 == 1 ? x + 0.1f * rng.next() : int(t) % 3 == 2 && x != 0 ? std::copysign(0.5f, x) : x;
            };
            const auto end = play("effect:Singer", {}, broken, 30, &late);
            verdict(end.size() > size_t(kRate * 29) && level(end, 1, 29) > -40, "Singer: a broken voice does not stop it");
        } else verdict(false, "Singer is there");
        // A hit on strings, tubes and bars: they ring in tune, for as long as it says
        if (PluginManager::instance().hasFeature(QStringLiteral("effect:Resonator"))) {
            int late = 0;
            dsp::Rng rng;
            std::vector<float> hit(480);
            for (float& v : hit) v = rng.next() * 0.5f;
            const auto in = [&](int i) { return i < int(hit.size()) ? hit[size_t(i)] : 0.f; };
            const auto tone = [](const std::vector<float>& x, double from, double hz) { double c = 0, s = 0; const size_t a = size_t(from * kRate), n = size_t(kRate / 2); for (size_t i = 0; i < n && a + i < x.size(); ++i) { const double w = 0.5 - 0.5 * std::cos(2 * M_PI * double(i) / double(n)), t = 2 * M_PI * hz * double(i) / kRate; c += w * x[a + i] * std::cos(t); s += w * x[a + i] * std::sin(t); } return 10 * std::log10((c * c + s * s) / double(n) / double(n) * 16 + 1e-20); };
            for (int body = 0; body < 3; ++body) {
                // A minor, a chord, on its first step then on its fourth
                const auto x = play("effect:Resonator", { { "Body", float(body) }, { "Key", 9 }, { "Scale", 1 }, { "Notes", 3 }, { "Octave", 4 }, { "Detune", 0 }, { "Decay", 3 }, { "Brightness", 1 }, { "Mix", 1 } }, in, 3, &late);
                const auto y = play("effect:Resonator", { { "Body", float(body) }, { "Key", 9 }, { "Scale", 1 }, { "Notes", 3 }, { "Step", 4 }, { "Octave", 4 }, { "Detune", 0 }, { "Decay", 3 }, { "Brightness", 1 }, { "Mix", 1 } }, in, 3, &late);
                const auto hz = [](int key) { return 440 * std::exp2((key - 69) / 12.0); };
                const double falls = tone(x, 0.5, hz(57)) - tone(x, 2, hz(57));
                bool chord = std::abs(falls - 30) < 2;
                for (const int k : { 57, 60, 64 }) chord &= tone(x, 0.5, hz(k)) > tone(x, 0.5, hz(k) * std::exp2(1 / 12.0)) + 15;
                for (const int k : { 62, 65, 69 }) chord &= tone(y, 0.5, hz(k)) > tone(y, 0.5, hz(k) * std::exp2(1 / 12.0)) + 15;
                fprintf(stderr, "     body %d: A falls by %.1f dB in a second and a half\n", body, falls);
                verdict(chord, "Resonator: a chord of the key, that dies when it should");
            }
            const auto loud = play("effect:Resonator", { { "Notes", 0 }, { "Octave", 5 }, { "Decay", 20 }, { "Detune", 0 }, { "Mix", 1 } }, [](int i) { return 0.9f * std::sin(float(std::fmod(2 * M_PI * 261.6256 * i / kRate, 2 * M_PI))); }, 8, &late);
            float most = 0;
            for (const float v : loud) most = std::max(most, std::abs(v));
            verdict(most > 0.2f && most < 1.01f, "Resonator: a sound in tune with it does not make it blow up");
        } else verdict(false, "Resonator is there");
        const auto line = [](const std::vector<float>& x, double from, double seconds, double hz) { double c = 0, s = 0; const size_t a = size_t(from * kRate), n = size_t(seconds * kRate); for (size_t i = 0; i < n && a + i < x.size(); ++i) { const double w = 0.5 - 0.5 * std::cos(2 * M_PI * double(i) / double(n)), t = 2 * M_PI * hz * double(i) / kRate; c += w * x[a + i] * std::cos(t); s += w * x[a + i] * std::sin(t); } return 10 * std::log10((c * c + s * s) / double(n) / double(n) * 16 + 1e-20); };
        const auto wave = [](double hz, int i) { return std::sin(float(2 * M_PI * std::fmod(hz * i / kRate, 1.0))); };
        // Every frequency by as many hertz, and only that way
        if (PluginManager::instance().hasFeature(QStringLiteral("effect:Shifter"))) {
            int late = 0;
            bool right = true;
            for (const double hz : { 80.0, 440.0, 9000.0 }) {
                const auto up = play("effect:Shifter", { { "Way", 0 }, { "Shift", 50 } }, [&](int i) { return 0.5f * wave(hz, i); }, 2.2, &late);
                const auto down = play("effect:Shifter", { { "Way", 1 }, { "Shift", 50 } }, [&](int i) { return 0.5f * wave(hz, i); }, 2.2, &late);
                right &= std::abs(line(up, 1, 1, hz + 50) + 6) < 0.5 && line(up, 1, 1, hz - 50) < -45 && line(up, 1, 1, hz) < -60;
                right &= std::abs(line(down, 1, 1, hz - 50) + 6) < 0.5 && line(down, 1, 1, hz + 50) < -45;
            }
            verdict(right, "Shifter: up is up, down is down, and nothing is left behind");
        } else verdict(false, "Shifter is there");
        // The speaker that turns: how many times a second the sound comes closer
        if (PluginManager::instance().hasFeature(QStringLiteral("effect:Rotary"))) {
            int late = 0;
            const auto still = play("effect:Rotary", { { "Speed", 0 }, { "Drive", 0 } }, [&](int i) { return 0.4f * wave(200, i); }, 5, &late);
            const auto fast = play("effect:Rotary", { { "Speed", 2 }, { "Fast", 6 }, { "Drive", 0 } }, [&](int i) { return 0.4f * wave(200, i); }, 5, &late);
            const auto beat = [&](const std::vector<float>& x) {       // the drum turns at 0.85 of the speed
                std::vector<float> power(x.size());
                float p = 0;
                for (size_t i = 0; i < x.size(); ++i) power[i] = p += (x[i] * x[i] - p) * 0.002f;
                return line(power, 2, 2.5, 6 * 0.85);
            };
            verdict(beat(fast) > beat(still) + 30 && level(still, 1, 4) > -20, "Rotary: it turns when it turns, and stands still when it is stopped");
        } else verdict(false, "Rotary is there");
        // The low note of the drums is the one of the kick, whatever the kick
        if (PluginManager::instance().hasFeature(QStringLiteral("effect:Drum Bus"))) {
            int late = 0;
            bool tuned = true;
            for (const double end : { 43.0, 55.0, 70.0 }) {
                const auto kick = [&](int i) { const double t = double(i % int(kRate / 2)) / kRate; return float(0.7 * std::exp(-t * 9) * std::sin(2 * M_PI * (end * t + (180 - end) / 40 * (1 - std::exp(-t * 40))))); };
                const auto bare = play("effect:Drum Bus", { { "Weight", 0 }, { "Snap", 0 }, { "Drive", 0 }, { "Glue", 0 } }, kick, 4, &late);
                const auto heavy = play("effect:Drum Bus", { { "Weight", 0.6f }, { "Length", 1 }, { "Snap", 0 }, { "Drive", 0 }, { "Glue", 0 } }, kick, 4, &late);
                double best = 0, most = -200;
                for (double hz = 35; hz < 80; hz += 0.5) if (const double v = line(heavy, 3.15, 0.33, hz); v > most) { most = v; best = hz; }
                fprintf(stderr, "     kick at %.0f Hz: the low note at %.1f Hz, %.1f dB louder\n", end, best, level(heavy, 3.15, 3.45) - level(bare, 3.15, 3.45));
                tuned &= std::abs(best - end) < 1.6 && level(heavy, 3.15, 3.45) > level(bare, 3.15, 3.45) + 4;
            }
            verdict(tuned, "Drum Bus: the low note is the one of the kick");
            const auto flat = play("effect:Drum Bus", { { "Weight", 1 }, { "Snap", 0 }, { "Drive", 0 }, { "Glue", 0 } }, [&](int i) { return 0.4f * wave(50, i); }, 4, &late);
            verdict(std::abs(level(flat, 2, 4) - 20 * std::log10(0.4 / std::sqrt(2))) < 0.5, "Drum Bus: a bass that is held is not doubled");
        } else verdict(false, "Drum Bus is there");
        // Peaks that are cut: never above the ceiling, no false notes, and nothing else is touched
        if (PluginManager::instance().hasFeature(QStringLiteral("effect:Clipper"))) {
            int late = 0;
            const auto quiet = [&](int i) { return 0.4f * wave(110, i) + 0.2f * wave(5000, i); };
            const auto same = play("effect:Clipper", { { "Ceiling", 0 }, { "Softness", 0.25f } }, quiet, 1, &late);
            bool exact = late > 0 && same.size() > 1000;
            for (size_t i = size_t(late); i < same.size(); ++i) exact &= same[i] == quiet(int(i) - late);
            verdict(exact, "Clipper: under the ceiling, the sound comes out as it came in");
            bool held = true;
            double falseNote = -200, louder = 0;
            for (const float soft : { 0.f, 0.5f, 1.f }) {
                const auto loud = play("effect:Clipper", { { "Drive", 12 }, { "Ceiling", -1 }, { "Softness", soft } }, [&](int i) { return 0.9f * wave(7000, i); }, 1.2, &late);
                for (const float v : loud) held &= std::abs(v) <= std::pow(10.f, -1 / 20.f) + 1e-5f;
                // Its fifth harmonic, 35 kHz, would be heard at 13 kHz
                falseNote = std::max(falseNote, line(loud, 0.1, 1, 13000) - line(loud, 0.1, 1, 7000));
                louder = level(loud, 0.1, 1.1);
            }
            fprintf(stderr, "     7 kHz cut by 12 dB: the false note is %.0f dB below, the level %.1f dB\n", -falseNote, louder);
            verdict(held, "Clipper: nothing goes above the ceiling");
            verdict(falseNote < -60, "Clipper: no false notes");
            const auto drum = [&](int i) { const double t = double(i % int(kRate / 2)) / kRate; return float(1.4 * std::exp(-t * 12) * wave(60, i)); };
            const auto cut = play("effect:Clipper", { { "Ceiling", -6 } }, drum, 2, &late), gone = play("effect:Clipper", { { "Ceiling", -6 }, { "Cut only", 1 } }, drum, 2, &late);
            double wrong = 0;
            for (size_t i = size_t(late); i < cut.size(); ++i) wrong = std::max(wrong, std::abs(double(cut[i]) + gone[i] - drum(int(i) - late)));
            verdict(wrong < 1e-5, "Clipper: what is heard and what is cut make the whole sound");
        } else verdict(false, "Clipper is there");
        // Peaks held back: also those between two samples, which only a converter goes through
        if (PluginManager::instance().hasFeature(QStringLiteral("effect:Limiter"))) {
            int late = 0;
            const auto highest = [&](const std::vector<float>& x) {
                Loudness meter;
                meter.prepare(float(kRate));
                meter.process(x.data(), x.data(), int(x.size()));
                return meter.truePeak();
            };
            const auto quiet = [&](int i) { return 0.4f * wave(110, i) + 0.2f * wave(5000, i); };
            const auto same = play("effect:Limiter", { { "Ceiling", -1 } }, quiet, 1, &late);
            bool exact = late > 0 && same.size() > 1000;
            for (size_t i = size_t(late); i < same.size(); ++i) exact &= same[i] == quiet(int(i) - late);
            verdict(exact, "Limiter: under the ceiling, the sound comes out as it came in");
            const auto high = play("effect:Limiter", { { "Gain", 6 }, { "Ceiling", -1 } }, [&](int i) { return 0.9f * std::sin(float(M_PI) * (float(i % 4) + 0.5f) / 2); }, 1, &late);
            dsp::Rng rng;
            const auto beat = play("effect:Limiter", { { "Gain", 9 }, { "Ceiling", -1 } }, [&](int i) {
                const float t = float(i % 12000) / 48000;
                return 0.7f * wave(55, i) + 0.6f * std::exp(-t * 40) * (0.5f * rng.next() + wave(3100, i));
            }, 2, &late);
            fprintf(stderr, "     ceiling -1 dB: true peaks at %.2f and %.2f dB\n", highest(high), highest(beat));
            verdict(highest(high) < -0.9f && highest(high) > -1.5f && highest(beat) < -0.8f, "Limiter: nothing above the ceiling, even between the samples");
            // What the limiter adds to a bass that it holds: almost nothing
            const auto bass = play("effect:Limiter", { { "Gain", 6 }, { "Ceiling", -1 }, { "Release", 500 } }, [&](int i) { return 0.9f * wave(1000, i); }, 1.5, &late);
            verdict(line(bass, 0.3, 1.2, 3000) - line(bass, 0.3, 1.2, 1000) < -50, "Limiter: the peaks are turned down, not cut");
        } else verdict(false, "Limiter is there");
        // A sound that says where it comes from: at 120 BPM a beat is 24000 samples
        if (PluginManager::instance().hasFeature(QStringLiteral("effect:Beat Repeat"))) {
            int late = 0;
            const auto where = [](int i) { return float(i) / float(1 << 20); };
            const auto cameFrom = [&](const std::vector<float>& x, int i) { return size_t(i) < x.size() ? int(std::lround(x[size_t(i)] * float(1 << 20))) : -1; };
            const auto end = play("effect:Beat Repeat", {}, where, 4.2, &late);
            bool same = true, again = true;
            for (int i = 0; i < 77000; i += 7) same &= end[size_t(i)] == where(i);
            for (int i = 97000; i < 96000 + 77000; i += 7) same &= end[size_t(i)] == where(i);
            for (const int bar : { 0, 96000 }) for (int turn = 1; turn < 4; ++turn) for (int k = 100; k < 5800; k += 50) again &= std::abs(cameFrom(end, bar + 72000 + turn * 6000 + k) - (bar + 72000 + k)) <= 1;
            verdict(same && late == 0, "Beat Repeat: between two repeats, the sound is left as it is");
            verdict(again, "Beat Repeat: the last beat of the bar is its first sixteenth, four times");
            const auto never = play("effect:Beat Repeat", { { "Chance", 0 } }, where, 4.2, &late);
            same = true;
            for (size_t i = 0; i < never.size(); ++i) same &= never[i] == where(int(i));
            verdict(same, "Beat Repeat: without a chance, nothing happens");
            const auto held = play("effect:Beat Repeat", { { "Hold", 1 }, { "Slice", 1 } }, where, 3, &late);
            again = true;
            for (int turn = 1; turn < 11; ++turn) for (int k = 100; k < 11800; k += 100) again &= std::abs(cameFrom(held, turn * 12000 + k) - k) <= 1;
            verdict(again, "Beat Repeat: held, it goes on with the same eighth");
            const auto higher = play("effect:Beat Repeat", { { "Slice", 0 }, { "Lasts", 4 }, { "Pitch", 12 } }, [&](int i) { return 0.5f * wave(300, i); }, 2, &late);
            verdict(line(higher, 0.1, 0.3, 300) > -8 && line(higher, 0.6, 0.3, 600) > -8 && line(higher, 1.1, 0.3, 1200) > -8, "Beat Repeat: each repeat an octave higher");
        } else verdict(false, "Beat Repeat is there");
        // An old record
        if (PluginManager::instance().hasFeature(QStringLiteral("effect:Vinyl"))) {
            int late = 0;
            const auto sine = [&](int i) { return 0.4f * wave(1000, i); };
            const auto clean = play("effect:Vinyl", { { "Dust", 0 }, { "Surface", 0 }, { "Wear", 0 }, { "Width", 1 }, { "Warp", 0 }, { "Unsteady", 0 } }, sine, 1, &late);
            bool same = late > 0;
            for (size_t i = size_t(late); i < clean.size(); ++i) same &= std::abs(clean[i] - sine(int(i) - late)) < 1e-6f;
            verdict(same, "Vinyl: a new record on a good turntable changes nothing, and comes in time");
            const auto bent = play("effect:Vinyl", { { "Dust", 0 }, { "Surface", 0 }, { "Wear", 0 }, { "Warp", 1 }, { "Unsteady", 0 } }, sine, 8, &late);
            // Cents, from how long a hundred waves take, and how many turns that makes
            std::vector<double> cents;
            double before = -1;
            int waves = 0;
            for (size_t i = 1000; i + 1 < bent.size(); ++i) if (bent[i] < 0 && bent[i + 1] >= 0 && waves++ % 100 == 0) {
                const double now = double(i) + double(bent[i]) / double(bent[i] - bent[i + 1]);
                if (before > 0) cents.push_back(1200 * std::log2(100 * 48.0 / (now - before)));
                before = now;
            }
            const auto [low, high] = std::minmax_element(cents.begin(), cents.end());
            fprintf(stderr, "     the pitch goes from %.1f to %.1f cents\n", *low, *high);
            verdict(*low < -8 && *low > -40 && *high > 8 && *high < 40, "Vinyl: the pitch goes round with the record");
            const auto dusty = play("effect:Vinyl", { { "Dust", 1 }, { "Surface", 0.5f } }, [](int) { return 0.f; }, 6, &late);
            float most = 0;
            for (const float v : dusty) most = std::max(most, std::abs(v));
            fprintf(stderr, "     noise at %.1f dB, the loudest click at %.2f\n", level(dusty, 1, 6), most);
            verdict(level(dusty, 1, 6) > -65 && level(dusty, 1, 6) < -30 && most > 0.02f && most < 0.7f, "Vinyl: dust and surface are heard, and are not too loud");
            const auto stops = play("effect:Vinyl", { { "Motor", 0 }, { "Stop time", 1 }, { "Dust", 0 }, { "Surface", 0 }, { "Warp", 0 }, { "Unsteady", 0 } }, sine, 2, &late);
            verdict(line(stops, 0.45, 0.1, 500) > line(stops, 0.45, 0.1, 1000) && level(stops, 1.1, 2) < -90, "Vinyl: the record slows down, and stops");
        } else verdict(false, "Vinyl is there");
        // Loud words, lost words, and a breath between them
        if (PluginManager::instance().hasFeature(QStringLiteral("effect:Rider"))) {
            int late = 0;
            const float parts[] = { 0.4f, 0.1f, 0.001f, 0.2f };
            const auto rides = play("effect:Rider", { { "Most up", 12 }, { "Most down", 12 } }, [&](int i) { return parts[i / int(kRate * 2) % 4] * wave(500, i); }, 16, &late);
            const double loud = level(rides, 9.2, 9.9), lost = level(rides, 11.2, 11.9), breath = level(rides, 13.2, 13.9), middle = level(rides, 15.2, 15.9);
            fprintf(stderr, "     from 12 dB apart to %.1f dB, the breath at %.0f dB\n", loud - lost, breath);
            verdict(late > 0 && std::abs(loud - lost) < 1.5 && std::abs(middle - lost) < 1.5 && breath < -50, "Rider: every word at the same level, and the breath left where it was");
        } else verdict(false, "Rider is there");
        // Bands that move: nothing under the threshold, as far as the gain above it, and back
        if (PluginManager::instance().hasFeature(QStringLiteral("effect:Dynamic EQ"))) {
            int late = 0;
            const auto steps = [](int i) { const double t = i / double(kRate); return float((t < 1 || t > 2 ? 0.004 : 0.4) * std::sin(t * 2 * M_PI * 250)); };
            const auto low = [](int i) { return 0.4f * float(std::sin(i * 2 * M_PI * 60 / kRate)); };
            const std::initializer_list<std::pair<const char*, float>> set = { { "Gain 1", -6.f }, { "Type 2", 0.f } };
            const auto out = play("effect:Dynamic EQ", set, steps, 3, &late), rest = play("effect:Dynamic EQ", set, low, 1, &late);
            const auto change = [&](const std::vector<float>& x, const std::function<float(int)>& in, double from, double to) { std::vector<float> was(x.size()); for (size_t i = 0; i < x.size(); ++i) was[i] = in(int(i)); return level(x, from, to) - level(was, from, to); };
            const double quiet = change(out, steps, 0.3, 0.9), loud = change(out, steps, 1.3, 1.9), after = change(out, steps, 2.95, 3);
            fprintf(stderr, "     quiet %.2f dB, loud %.2f dB, after %.2f dB, other notes %.2f dB\n", quiet, loud, after, change(rest, low, 0.3, 0.9));
            verdict(std::abs(quiet) < 0.15 && std::abs(loud + 6) < 0.4 && std::abs(after) < 0.3 && std::abs(change(rest, low, 0.3, 0.9)) < 0.6 && late == 0, "Dynamic EQ: a band moves while its frequencies are loud, and comes back");
        } else verdict(false, "Dynamic EQ is there");
        // The note goes to the editor through the meter
        if (PluginManager::instance().hasFeature(QStringLiteral("effect:Tuner"))) {
            const auto t = effectForFeature(QStringLiteral("effect:Tuner"));
            const auto& infos = effectParams(t);
            QString err;
            bool ok = true, same = true;
            for (const double key : { 28.0, 45.2, 69.0, 81.9, 0.0 }) {       // the low E of a bass, a guitar a little high, A 440, a note too low, nothing
                auto plug = PluginHost::load(PluginManager::instance().nativeBundle(nativeProvides(t)), false, kRate, kBlock, &err);
                if (!plug) { ok = false; break; }
                sendParams(*plug, infos, defaultValues(infos));
                std::vector<float> l(kBlock), r(kBlock);
                double phase = 0;
                for (int b = 0; b < int(0.8 * kRate / kBlock); ++b) {
                    for (float& v : l) { phase += 440 * std::exp2((key - 69) / 12) / kRate; v = key > 0 ? float(0.2 * std::sin(2 * M_PI * phase) + 0.1 * std::sin(4 * M_PI * phase + 1)) : 0.f; }
                    r = l;
                    const auto in = l;
                    plug->process(l.data(), r.data(), kBlock, {}, TransportInfo { 120.0, 0.0, true });
                    same &= l == in;
                }
                const double found = plug->outputValue(AudioEngine::kMeterParamId) * 48 / 0.375;
                ok &= std::abs(found - key) < 0.01;
            }
            verdict(ok, "Tuner: the right note, to a hundredth of a semitone");
            verdict(same, "Tuner: the sound goes through untouched");
        } else verdict(false, "Tuner is there");
    }
    // A loudspeaker of one's own: one that repeats after 100 samples makes the amplifier repeat
    if (PluginManager::instance().hasFeature(QStringLiteral("effect:Amp"))) {
        const auto t = effectForFeature(QStringLiteral("effect:Amp"));
        const auto& infos = effectParams(t);
        QString err;
        const auto play = [&](const char* speaker) {
            std::vector<float> out, l(kBlock), r(kBlock), own(400, 0.f), values = defaultValues(infos);
            own[20] = own[120] = 0.5f;
            for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == QStringLiteral("Speaker")) values[i] = float(infos[i].choices.indexOf(QLatin1String(speaker)));
            auto plug = PluginHost::load(PluginManager::instance().nativeBundle(nativeProvides(t)), false, kRate, kBlock, &err);
            if (!plug) return out;
            plug->setSound(own.data(), own.data(), int(own.size()), kRate);
            sendParams(*plug, infos, values);
            dsp::Rng rng;
            for (int b = 0; b < 200; ++b) {
                if (b == 100) plug->setSound(own.data(), own.data(), int(own.size()), kRate);       // another file while it plays
                for (int i = 0; i < kBlock; ++i) l[size_t(i)] = r[size_t(i)] = 0.1f * rng.next();
                plug->process(l.data(), r.data(), kBlock, {}, TransportInfo { 120.0, 0.0, true });
                out.insert(out.end(), l.begin(), l.end());
            }
            return out;
        };
        const auto none = play("None"), own = play("Your own");
        double wrong = 0, all = 0;
        const double each = 0.8 / std::sqrt(2.0);
        for (size_t i = 400; i < own.size() && i < none.size(); ++i) { const double want = (none[i] + none[i - 100]) * each; wrong += (own[i] - want) * (own[i] - want); all += want * want; }
        verdict(all > 0 && wrong < 1e-6 * all, "Amp: a loudspeaker from a file");
    }
    // The tubes of an amplifier add harmonics of the note, and nothing else that can be heard
    if (PluginManager::instance().hasFeature(QStringLiteral("effect:Amp"))) {
        double worst = -200;
        for (const float model : { 0.f, 1.f, 2.f, 3.f }) {
            const double hz = 2500.25;
            const auto x = through(QStringLiteral("Amp"), { { QStringLiteral("Amp"), model }, { QStringLiteral("Gain"), 0.8f }, { QStringLiteral("Speaker"), 4.f } }, hz)[0];
            constexpr int size = 65536;
            std::vector<std::complex<float>> a(size);
            for (int i = 0; i < size && i < int(x.size()); ++i) a[size_t(i)] = x[size_t(i)] * float(0.5 - 0.5 * std::cos(2 * M_PI * i / size));
            fft(a);
            double on = 0, off = 0;
            for (int i = 60; i < size / 2; ++i) {
                const double f = i * double(kRate) / size, away = std::abs(f / hz - std::round(f / hz)) * hz;
                (away < 5 ? on : off) += std::norm(a[size_t(i)]);
            }
            worst = std::max(worst, 10 * std::log10(off / std::max(on, 1e-12) + 1e-12));
        }
        const auto quiet = through(QStringLiteral("Amp"), { { QStringLiteral("Amp"), 2.f }, { QStringLiteral("Gain"), 1.f } }, 0)[0];
        fprintf(stderr, "     what is not a harmonic: %.0f dB\n", worst);
        verdict(worst < -45 && level(quiet) < 1e-4, "Amp is clean between the harmonics, and silent when nothing plays");
    }
    // The curve that is drawn is what the plugin does to the sound
    if (PluginManager::instance().hasFeature(QStringLiteral("effect:Filter"))) {
        double worst = 0;
        for (const int type : { 0, 1, 2 }) for (const double hz : { 200.0, 900.0, 4000.0 }) {
            dsp::Svf filter;
            filter.set(kRate, 900, 0.7f);
            const double heard = 20 * std::log10(level(through(QStringLiteral("Filter"), { { QStringLiteral("Type"), float(type) }, { QStringLiteral("Frequency"), 900.f }, { QStringLiteral("Resonance"), 0.7f }, { QStringLiteral("Mix"), 0.8f } }, hz)[0]) / 0.5 + 1e-9);
            worst = std::max(worst, std::abs(heard - filter.response(hz, kRate, type, 0.8)));
        }
        fprintf(stderr, "     Filter: %.2f dB apart at most\n", worst);
        verdict(worst < 0.3, "the curve of the filter is what it does");
    }
    // Pictures measured on the effect: each has one, and it shows what is known of a few of them
    {
        using Test = EffectProbe::Test;
        const auto measure = [&](EffectType t, Test test, std::initializer_list<std::pair<const char*, float>> set, double beats = 4) {
            const auto& infos = effectParams(t);
            EffectProbe::Request r { t, defaultValues(infos), test, 120, beats, nullptr };
            for (const auto& [name, v] : set) for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == QLatin1String(name)) r.values[i] = v;
            const auto plug = EffectProbe::load(t);
            return plug ? EffectProbe::measure(*plug, r) : EffectProbe::Picture {};
        };
        bool all = true;
        int count = 0;
        for (const auto t : nativeEffects()) {
            const EffectGraph& graph = EffectGraph::of(t);
            if (!graph.isMeasured()) continue;
            const auto test = graph.kind == EffectGraph::Kind::Shape ? Test::Shape : graph.kind == EffectGraph::Kind::Echoes ? Test::Echoes : graph.kind == EffectGraph::Kind::Hit ? Test::Hit : Test::Level;
            const auto x = measure(t, test, {}, graph.beats);
            float most = 0;
            bool finite = true;
            for (const auto* side : { &x.left, &x.right }) for (const float v : *side) { finite &= std::isfinite(v); most = std::max(most, std::abs(v)); }
            if (!finite || most < 0.05f || most > 8 || x.seconds <= 0) { all = false; fprintf(stderr, "     no picture: %s\n", qPrintable(nativeProvides(t))); }
            ++count;
        }
        verdict(all && count >= 15, "effects that are measured all have a picture");
        const auto at = [](const std::vector<float>& x, double ms) { float v = 0; for (int i = int(ms) - 2; i <= int(ms) + 6; ++i) if (i >= 0 && size_t(i) < x.size()) v = std::max(v, x[size_t(i)]); return v; };
        const auto delay = measure(effectForFeature(QStringLiteral("effect:Delay")), Test::Echoes, { { "Time", 1 }, { "Feedback", 0.5f }, { "Mix", 0.5f } });
        verdict(at(delay.left, 0) > 0.1f && at(delay.left, 250) > 0.05f && at(delay.left, 125) < 0.01f, "echoes are drawn when they are heard");
        const auto clip = measure(effectForFeature(QStringLiteral("effect:Clipper")), Test::Shape, { { "Ceiling", -6 }, { "Softness", 0 } });
        double wrong = clip.left.empty() ? 1 : 0;
        for (size_t i = 0; i < clip.left.size(); ++i) wrong = std::max(wrong, std::abs(double(clip.left[i]) - std::clamp(double(clip.before[i]), -0.5012, 0.5012)));
        verdict(wrong < 0.03, "the wave of the Clipper is cut where it says, at the same place as the one before");
        const auto pump = measure(effectForFeature(QStringLiteral("effect:Pump")), Test::Level, { { "Amount", 1 } });
        verdict(at(pump.left, 20) < 0.3f && at(pump.left, 480) > 0.9f && at(pump.left, 1020) < 0.3f, "the pump goes down on the beats of its picture");
    }
    for (const auto t : nativeEffects()) {
        const EffectGraph& graph = EffectGraph::of(t);
        if (graph.kind != EffectGraph::Kind::Eq || graph.moves) continue;
        const auto& infos = effectParams(t);
        std::vector<std::pair<QString, float>> settings;
        std::vector<float> values = defaultValues(infos);
        const auto set = [&](int param, float v) { if (param >= 0) { values[size_t(param)] = v; settings.push_back({ infos[size_t(param)].name, v }); } };
        for (size_t i = 0; i < graph.bands.size(); ++i) {
            const auto& b = graph.bands[i];
            if (b.shape >= 0) set(b.shape, float((i + 1) % size_t(infos[size_t(b.shape)].choices.size())));
            set(b.freq, std::clamp(150.f * std::pow(2.f, float(i)), infos[size_t(b.freq)].min, infos[size_t(b.freq)].max));
            set(b.gain, i % 2 ? 6.f : -5.f);
            set(b.q, 1.5f);
        }
        double worst = 0;
        for (const double hz : { 60.0, 300.0, 1000.0, 3500.0, 9000.0 }) {
            double drawn = 0;
            for (const auto& b : graph.bands) drawn += graph.filterOf(b, infos, values, kRate).response(hz, kRate);
            const double heard = 20 * std::log10(level(through(effectName(t), settings, hz)[0]) / 0.5 + 1e-9);
            if (drawn > -60) worst = std::max(worst, std::abs(drawn - heard));
        }
        fprintf(stderr, "     %s: %.2f dB apart at most\n", qPrintable(effectName(t)), worst);
        verdict(worst < 0.3, "the curve of an equalizer is what it does");
    }
    fprintf(stderr, failures ? "SELFTEST FAILED (%d)\n" : "SELFTEST OK\n", failures);
    return failures;
}

} // namespace halfstar

#include "Finish.h"
#include "App.h"
#include "Params.h"
#include "NativePlugins.h"
#include "PluginManager.h"
#include "audio/EffectProbe.h"
#include "audio/Fft.h"
#include "audio/Loudness.h"
#include "halfstar/kit/EqBand.h"

#include <algorithm>
#include <cmath>

namespace halfstar::finish {

static constexpr double kPi = 3.14159265358979323846;
static constexpr float kCeiling = -1.f;         // dB: room for the MP3s that the stores make
static constexpr float kCrushed = 8.f;          // dB: a limiter that holds more than this is heard

double bandHz(int band) { return 1000 * std::pow(2.0, (band - 16) / 3.0); }

Tone toneOf(const std::vector<float>& L, const std::vector<float>& R, double sampleRate) {
    constexpr size_t SIZE = 16384;
    Tone out;
    out.fill(-120);
    const size_t n = std::min(L.size(), R.size());
    if (n < SIZE) return out;
    const size_t hop = std::max(SIZE / 2, (n - SIZE) / 800);
    std::vector<std::array<double, BANDS>> moments;
    std::vector<double> energy;
    std::vector<std::complex<float>> x(SIZE);
    for (size_t at = 0; at + SIZE <= n; at += hop) {
        // Both sides at once: the two halves of a complex signal, whose energies add up
        for (size_t i = 0; i < SIZE; ++i) x[i] = std::complex<float>(L[at + i], R[at + i]) * float(0.5 - 0.5 * std::cos(2 * kPi * double(i) / SIZE));
        fft(x);
        auto& m = moments.emplace_back();
        double all = 0;
        for (int b = 0; b < BANDS; ++b) {
            const double from = bandHz(b) * std::pow(2.0, -1 / 6.0) * SIZE / sampleRate, to = std::min(double(SIZE / 2 - 1), bandHz(b) * std::pow(2.0, 1 / 6.0) * SIZE / sampleRate);
            double sum = 0;
            for (size_t k = size_t(from + 0.5); double(k) < to + 0.5; ++k) {
                // a bin that is shared by two bands
                const double part = std::clamp(std::min(double(k) + 0.5, to) - std::max(double(k) - 0.5, from), 0.0, 1.0);
                sum += part * double(std::norm(x[k]) + std::norm(x[SIZE - k]));
            }
            m[size_t(b)] = sum;
            all += sum;
        }
        energy.push_back(all);
    }
    const double floor = *std::max_element(energy.begin(), energy.end()) * 0.05;
    std::array<double, BANDS> sum {};
    int count = 0;
    for (size_t i = 0; i < moments.size(); ++i) {
        if (energy[i] < floor || energy[i] <= 0) continue;
        ++count;
        for (size_t b = 0; b < BANDS; ++b) sum[b] += moments[i][b];
    }
    for (size_t b = 0; b < BANDS; ++b) out[b] = count ? 10 * std::log10(sum[b] / count + 1e-12) : -120;
    return out;
}

// The bass in front, then a slope down to the air: what most finished songs share, whatever the style
const Tone& usualTone() {
    static const Tone tone = [] {
        const std::vector<std::pair<double, double>> points { { 25, -9 }, { 32, -5 }, { 40, -2 }, { 50, 0 }, { 80, 0.5 }, { 100, 0 }, { 125, -1 }, { 200, -3 }, { 315, -4.5 }, { 500, -5.5 },
                                                              { 1000, -7.5 }, { 2000, -10 }, { 4000, -12.5 }, { 6300, -14.2 }, { 10000, -16.5 }, { 16000, -23 } };
        Tone t;
        for (int b = 0; b < BANDS; ++b) {
            const double hz = bandHz(b);
            size_t i = 1;
            while (i + 1 < points.size() && points[i].first < hz) ++i;
            const auto& [f0, v0] = points[i - 1];
            const auto& [f1, v1] = points[i];
            t[size_t(b)] = v0 + (v1 - v0) * std::clamp(std::log(hz / f0) / std::log(f1 / f0), 0.0, 1.0);
        }
        return t;
    }();
    return tone;
}

std::vector<Band> bandsFor(const Tone& now, const Tone& wanted, float strength, float most) {
    std::vector<Band> bands {
        { 70, "Low shelf", "more weight", "less boom" },
        { 160, "Bell", "warmer", "less thick" },
        { 400, "Bell", "fuller", "less muddy" },
        { 1000, "Bell", "more body", "less nasal" },
        { 2500, "Bell", "more present", "less hard" },
        { 5500, "Bell", "clearer", "softer" },
        { 10000, "High shelf", "more air", "less hiss" },
    };
    constexpr double RATE = 48000;
    // Loudness is for the limiter: only the shape counts here
    double sum = 0;
    int count = 0;
    for (int b = 0; b < BANDS; ++b) if (bandHz(b) > 60 && bandHz(b) < 11000 && now[size_t(b)] > -110) { sum += wanted[size_t(b)] - now[size_t(b)]; ++count; }
    if (!count || strength <= 0) return bands;
    const double level = sum / count;
    std::array<double, BANDS> want {}, weight {};
    for (int b = 0; b < BANDS; ++b) {
        const double away = wanted[size_t(b)] - now[size_t(b)] - level;
        // Nothing there: a song without a bass does not need one. And a little apart is only its own taste
        weight[size_t(b)] = away > 16 || now[size_t(b)] < -110 ? 0 : bandHz(b) < 35 || bandHz(b) > 13000 ? 0.3 : 1;
        want[size_t(b)] = std::clamp((away > 0 ? 1 : -1) * std::max(0.0, std::abs(away) - 1.5) * double(strength), -1.3 * double(most), 1.3 * double(most));
    }
    // Least squares: all the bands together, since each reaches into the others
    const size_t n = bands.size();
    std::vector<std::array<double, BANDS>> reach(n);
    for (size_t i = 0; i < n; ++i) {
        dsp::EqBand eq;
        eq.set(dsp::EqBand::shapeOf(bands[i].shape), float(RATE), float(bands[i].hz), 3, 0.7071f);
        for (int b = 0; b < BANDS; ++b) reach[i][size_t(b)] = eq.response(bandHz(b), RATE) / 3;
    }
    std::vector<std::vector<double>> a(n, std::vector<double>(n + 1, 0.0));
    for (size_t i = 0; i < n; ++i) {
        for (size_t b = 0; b < BANDS; ++b) {
            for (size_t j = 0; j < n; ++j) a[i][j] += weight[b] * reach[i][b] * reach[j][b];
            a[i][n] += weight[b] * reach[i][b] * want[b];
        }
        a[i][i] += 0.6;     // small moves rather than large ones that cancel each other
    }
    for (size_t i = 0; i < n; ++i) for (size_t k = 0; k < n; ++k) {     // symmetrical and positive: no pivot is needed
        if (k == i) continue;
        const double f = a[k][i] / a[i][i];
        for (size_t j = i; j <= n; ++j) a[k][j] -= f * a[i][j];
    }
    for (size_t i = 0; i < n; ++i) {
        const float gain = std::clamp(float(std::round(a[i][n] / a[i][i] * 10) / 10), -most, most);
        bands[i].gain = std::abs(gain) < 0.5f ? 0.f : gain;
    }
    return bands;
}

static int paramOf(EffectType type, const QString& name) {
    const auto& infos = effectParams(type);
    for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == name) return int(i);
    return -1;
}
static void set(EffectSlot& e, const QString& name, float v) {
    if (const int i = paramOf(e.type, name); i >= 0 && size_t(i) < e.params.size()) e.params[size_t(i)] = v;
}
static EffectSlot made(EffectType type) {
    EffectSlot e;
    e.type = type;
    e.params = defaultValues(effectParams(type));
    e.finish = true;
    return e;
}

// A sound through an effect. How much it is turned down is kept by moment
static bool through(const EffectSlot& e, float rate, std::vector<float>& L, std::vector<float>& R, std::vector<float>* less, const std::function<bool(double)>& progress) {
    const auto plug = EffectProbe::load(e.type, rate);
    if (!plug) return false;
    const auto& infos = effectParams(e.type);
    for (size_t i = 0; i < infos.size(); ++i) plug->setParameter(int(i), infos[i].toNorm(e.params[i]));
    plug->reset();
    constexpr size_t BLOCK = EffectProbe::BLOCK;
    std::vector<float> l(BLOCK), r(BLOCK);
    TransportInfo t;
    t.offline = true;
    for (size_t at = 0; at < L.size(); at += BLOCK) {
        const size_t n = std::min(BLOCK, L.size() - at);
        std::copy_n(L.begin() + long(at), n, l.begin());
        std::copy_n(R.begin() + long(at), n, r.begin());
        plug->process(l.data(), r.data(), int(n), {}, t);
        std::copy_n(l.begin(), n, L.begin() + long(at));
        std::copy_n(r.begin(), n, R.begin() + long(at));
        if (less) less->push_back(float(plug->outputValue(AudioEngine::kMeterParamId) * 48));
        if (progress && at / BLOCK % 2048 == 0 && !progress(double(at) / double(L.size()))) return false;
    }
    return true;
}
static float loudnessOf(const std::vector<float>& L, const std::vector<float>& R, float rate, float* peak = nullptr) {
    Loudness m;
    m.prepare(rate);
    m.process(L.data(), R.data(), int(L.size()));
    if (peak) *peak = m.truePeak();
    return m.integrated();
}

bool run(const Goal& goal, const std::function<bool(double)>& progress, Report& out, QString* error) {
    auto& a = App::get();
    Project& p = a.project();
    const auto fail = [&](const QString& why) { if (error && error->isEmpty()) *error = why; return false; };
    const EffectType eqType = effectForFeature(QStringLiteral("effect:Parametric EQ"));
    const bool canEq = !effectParams(eqType).empty() && !PluginManager::instance().nativeBundle(QStringLiteral("effect:Parametric EQ")).isEmpty();
    if (!PluginManager::instance().hasFeature(nativeProvides(EffectType::Limiter))) return fail(QStringLiteral("The Limiter plugin is turned off."));
    const float rate = a.engine().sampleRate();

    // The song as it comes to the end of the master, without what a first time added there
    std::vector<EffectSlot> kept;
    float fader = 0;
    bool moves = false;
    {
        auto g = p.lock();
        kept = p.master.effects;
        fader = dsp::faderGain(p.master.volume);
        moves = std::any_of(p.clips.begin(), p.clips.end(), [](const Clip& c) { return c.type == ClipType::Automation && c.paramId == QStringLiteral("tr/%1/vol").arg(MASTER_ID); });
        for (EffectSlot& e : p.master.effects) if (e.finish) e.bypass = true;
        // The limiter that every song has at the end is the one that will be set
        if (auto& fx = p.master.effects; !fx.empty() && fx.back().type == EffectType::Limiter) fx.back().bypass = true;
    }
    std::vector<float> L, R;
    float before = -100;
    AudioEngine::ExportOptions o;
    o.tailSeconds = 0;
    o.track = MASTER_ID;
    o.trackL = &L;
    o.trackR = &R;
    const bool rendered = a.engine().exportSong(o, [&](double done) { return !progress || progress(done * 0.6); }, error);
    { auto g = p.lock(); p.master.effects = kept; ++p.structureVersion; }
    if (!rendered) return false;
    if (loudnessOf(L, R, rate) < -60) return fail(QStringLiteral("Nothing is heard in this song."));
    // The one that is heard today, for the numbers
    {
        std::vector<float> l = L, r = R;
        for (const EffectSlot& e : kept) if (!e.bypass && (e.finish || &e == &kept.back()) && (e.finish || e.type == EffectType::Limiter)) through(e, rate, l, r, nullptr, {});
        before = loudnessOf(l, r, rate) + 20 * std::log10(std::max(1e-5f, fader));
    }

    // Tone. A song that is chosen can be further away than what all songs have in common
    EffectSlot eq = made(canEq ? eqType : EffectType::EQ);
    Report done;
    done.before = before;
    if (canEq && goal.tone > 0) {
        const Tone now = toneOf(L, R, double(rate));
        const Tone wanted = goal.reference ? toneOf(goal.reference->left, goal.reference->right, double(goal.reference->sampleRate)) : usualTone();
        int n = 1;
        for (const Band& b : bandsFor(now, wanted, goal.tone, goal.reference ? 8.f : 4.f)) {
            if (b.gain == 0) continue;
            const auto& shapes = effectParams(eqType)[size_t(std::max(0, paramOf(eqType, QStringLiteral("Type %1").arg(n))))].choices;
            set(eq, QStringLiteral("Type %1").arg(n), float(std::max<qsizetype>(0, shapes.indexOf(QLatin1String(b.shape)))));
            set(eq, QStringLiteral("Freq %1").arg(n), float(b.hz));
            set(eq, QStringLiteral("Gain %1").arg(n), b.gain);
            set(eq, QStringLiteral("Q %1").arg(n), 0.7071f);
            ++n;
            done.tone << QStringLiteral("%1 %2: %3%4 dB, %5").arg(b.hz < 100 ? QStringLiteral("Under") : b.hz > 9000 ? QStringLiteral("Over") : QStringLiteral("Around"),
                                                                 b.hz < 100 ? QStringLiteral("100 Hz") : b.hz >= 1000 ? QStringLiteral("%1 kHz").arg(b.hz / 1000) : QStringLiteral("%1 Hz").arg(b.hz),
                                                                 b.gain > 0 ? QStringLiteral("+") : QStringLiteral("−")).arg(double(std::abs(b.gain)), 0, 'f', 1).arg(QLatin1String(b.gain > 0 ? b.more : b.less));
        }
        if (n > 1 && !through(eq, rate, L, R, nullptr, [&](double x) { return !progress || progress(0.6 + 0.08 * x); })) return fail(QStringLiteral("It was stopped."));
    }

    // Loudness: a few tries, each nearer
    EffectSlot limiter = made(EffectType::Limiter);
    if (!kept.empty() && kept.back().type == EffectType::Limiter && !kept.back().finish) { limiter = kept.back(); limiter.finish = true; limiter.bypass = false; limiter.trim = 0; limiter.amount = 1; limiter.part = EffectPart::All; }
    set(limiter, QStringLiteral("Ceiling"), kCeiling);
    float gain = goal.lufs - loudnessOf(L, R, rate), down = 0;
    constexpr int TRIES = 4;
    for (int i = 0; i < TRIES; ++i) {
        // A song that is louder than that already: turned down before the limiter
        gain = std::clamp(gain, -24.f, 24.f);
        down = std::min(0.f, gain);
        set(limiter, QStringLiteral("Gain"), std::max(0.f, gain));
        std::vector<float> l = L, r = R, less;
        if (down < 0) for (auto* side : { &l, &r }) for (float& v : *side) v *= dsp::dbToGain(down);
        if (!through(limiter, rate, l, r, &less, [&](double x) { return !progress || progress(0.68 + 0.32 * (i + x) / TRIES); })) return fail(QStringLiteral("It was stopped."));
        done.after = loudnessOf(l, r, rate, &done.peak);
        // The hardest moments, one in twenty
        std::sort(less.begin(), less.end());
        const float held = less.empty() ? 0.f : less[less.size() * 19 / 20], missing = goal.lufs - done.after;
        if (held > kCrushed + 0.5f) { gain -= held - kCrushed; done.held = true; continue; }
        if (std::abs(missing) < 0.15f || (done.held && missing > 0)) break;
        gain += missing;
    }

    auto g = p.lock();
    std::vector<EffectSlot> chain;
    int eqId = 0, limiterId = 0;
    for (const EffectSlot& e : kept) {
        if (e.finish || (&e == &kept.back() && e.type == EffectType::Limiter)) { (e.type == EffectType::Limiter ? limiterId : eqId) = e.uid; continue; }
        chain.push_back(e);
    }
    if (!done.tone.isEmpty() || down < 0) {
        eq.uid = eqId ? eqId : p.newId();
        set(eq, canEq ? QStringLiteral("Output") : QString(), std::round(down * 10) / 10);
        if (canEq) chain.push_back(eq);
    }
    limiter.uid = limiterId ? limiterId : p.newId();
    chain.push_back(limiter);
    p.master.effects = std::move(chain);
    if (!moves) p.master.volume = std::clamp(std::sqrt(1.f / dsp::faderGain(1.f)), 0.f, 1.f);      // what was measured is what is heard
    ++p.structureVersion;
    out = done;
    return true;
}

} // namespace halfstar::finish

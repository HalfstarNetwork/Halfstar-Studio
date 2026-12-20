#include "Effects.h"

#include <array>

namespace halfstar::dsp {

// ---------------------------------------------------------------------------
// Égaliseur : coupe-bas, plateau grave, cloche médium, plateau aigu, coupe-haut
// ---------------------------------------------------------------------------
class EqEffect : public Effect {
    float sr = 48000;
    Biquad hp, low, mid, high, lp;
    std::array<float, EqP::Count> last {};
    void update(const float* p) {
        using namespace EqP;
        hp.set(Biquad::HighPass, sr, p[LowCut], 0.707f);
        low.set(Biquad::LowShelf, sr, p[LowFreq], 0.707f, p[LowGain]);
        mid.set(Biquad::Peak, sr, p[MidFreq], p[MidQ], p[MidGain]);
        high.set(Biquad::HighShelf, sr, p[HighFreq], 0.707f, p[HighGain]);
        lp.set(Biquad::LowPass, sr, p[HighCut], 0.707f);
        std::copy(p, p + Count, last.begin());
    }
public:
    void prepare(float s) override { sr = s; last.fill(-1e9f); reset(); }
    void reset() override { hp.reset(); low.reset(); mid.reset(); high.reset(); lp.reset(); }
    void process(float* L, float* R, int n, const float* p, const EffectContext&) override {
        using namespace EqP;
        if (!std::equal(p, p + Count, last.begin())) update(p);
        bool useHp = p[LowCut] > 21.f, useLow = std::abs(p[LowGain]) > 0.05f, useMid = std::abs(p[MidGain]) > 0.05f;
        bool useHigh = std::abs(p[HighGain]) > 0.05f, useLp = p[HighCut] < 19900.f;
        for (int i = 0; i < n; ++i) {
            for (int c = 0; c < 2; ++c) {
                float x = c == 0 ? L[i] : R[i];
                if (useHp) x = hp.process(x, c);
                if (useLow) x = low.process(x, c);
                if (useMid) x = mid.process(x, c);
                if (useHigh) x = high.process(x, c);
                if (useLp) x = lp.process(x, c);
                (c == 0 ? L[i] : R[i]) = x;
            }
        }
    }
};

// ---------------------------------------------------------------------------
// Compresseur (détection crête lissée, genou doux) avec sidechain externe
// ---------------------------------------------------------------------------
class CompressorEffect : public Effect {
    float sr = 48000, env = 0, gr = 0;
public:
    void prepare(float s) override { sr = s; env = 0; }
    void reset() override { env = 0; }
    float gainReductionDb() const override { return gr; }
    void process(float* L, float* R, int n, const float* p, const EffectContext& ctx) override {
        using namespace CompP;
        float thr = p[Threshold], ratio = std::max(1.f, p[Ratio]);
        float att = std::exp(-1.f / (sr * p[Attack] * 0.001f));
        float rel = std::exp(-1.f / (sr * p[Release] * 0.001f));
        float makeup = dbToGain(p[Makeup]), mix = p[Mix];
        bool side = p[Sidechain] >= 0.5f && ctx.sideL;
        const float knee = 6.f;
        float maxGr = 0;
        for (int i = 0; i < n; ++i) {
            float det = side ? std::max(std::abs(ctx.sideL[i]), std::abs(ctx.sideR[i]))
                             : std::max(std::abs(L[i]), std::abs(R[i]));
            float coef = det > env ? att : rel;
            env = det + (env - det) * coef;
            float lvl = gainToDb(env);
            float over = lvl - thr, red = 0;
            if (over > knee / 2) red = over * (1 - 1 / ratio);
            else if (over > -knee / 2) { float x = over + knee / 2; red = (1 - 1 / ratio) * x * x / (2 * knee); }
            maxGr = std::max(maxGr, red);
            float g = dbToGain(-red) * makeup;
            L[i] = L[i] * (1 - mix) + L[i] * g * mix;
            R[i] = R[i] * (1 - mix) + R[i] * g * mix;
        }
        gr = maxGr;
    }
};

// ---------------------------------------------------------------------------
// Réverbération : réseau de 8 filtres en peigne amortis + 4 passe-tout par canal
// (topologie classique de Schroeder/Moorer, coefficients maison)
// ---------------------------------------------------------------------------
class ReverbEffect : public Effect {
    struct Comb { DelayLine d; float store = 0; int len = 0; };
    struct AllPass { DelayLine d; int len = 0; };
    float sr = 48000;
    Comb combs[2][8];
    AllPass aps[2][4];
    DelayLine pre[2];
    Biquad wetHp;
    float lastLowCut = -1;
public:
    void prepare(float s) override {
        sr = s;
        static const int combT[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
        static const int apT[4] = { 556, 441, 341, 225 };
        float k = sr / 44100.f;
        for (int c = 0; c < 2; ++c) {
            int spread = c * 23;
            for (int i = 0; i < 8; ++i) { combs[c][i].len = int((combT[i] + spread) * k); combs[c][i].d.resize(combs[c][i].len + 2); }
            for (int i = 0; i < 4; ++i) { aps[c][i].len = int((apT[i] + spread) * k); aps[c][i].d.resize(aps[c][i].len + 2); }
            pre[c].resize(int(sr * 0.13f));
        }
        lastLowCut = -1;
    }
    void reset() override {
        for (int c = 0; c < 2; ++c) {
            for (auto& cb : combs[c]) { cb.d.clear(); cb.store = 0; }
            for (auto& a : aps[c]) a.d.clear();
            pre[c].clear();
        }
        wetHp.reset();
    }
    void process(float* L, float* R, int n, const float* p, const EffectContext&) override {
        using namespace RevP;
        float fb = 0.7f + 0.28f * p[Size];
        float damp = p[Damping] * 0.6f;
        float width = p[Width], mix = p[Mix];
        float preD = std::max(1.f, p[PreDelay] * 0.001f * sr);
        if (p[LowCut] != lastLowCut) { wetHp.set(Biquad::HighPass, sr, p[LowCut], 0.707f); lastLowCut = p[LowCut]; }
        float w1 = width * 0.5f + 0.5f, w2 = (1 - width) * 0.5f;
        for (int i = 0; i < n; ++i) {
            float in = (L[i] + R[i]) * 0.5f * 0.03f;
            float out[2];
            for (int c = 0; c < 2; ++c) {
                pre[c].push(in);
                float x = pre[c].read(preD);
                float acc = 0;
                for (auto& cb : combs[c]) {
                    float y = cb.d.read(float(cb.len));
                    cb.store = y * (1 - damp) + cb.store * damp;
                    cb.d.push(x + cb.store * fb);
                    acc += y;
                }
                for (auto& a : aps[c]) {
                    float buf = a.d.read(float(a.len));
                    float y = -acc + buf;
                    a.d.push(acc + buf * 0.5f);
                    acc = y;
                }
                out[c] = wetHp.process(acc, c);
            }
            float wl = out[0] * w1 + out[1] * w2, wr = out[1] * w1 + out[0] * w2;
            L[i] = L[i] * (1 - mix) + wl * mix * 2.f;
            R[i] = R[i] * (1 - mix) + wr * mix * 2.f;
        }
    }
};

// ---------------------------------------------------------------------------
// Délai synchronisé au tempo, ping-pong, filtrage des répétitions
// ---------------------------------------------------------------------------
class DelayEffect : public Effect {
    float sr = 48000;
    DelayLine d[2];
    Svf tone[2];
    Smoothed time;
public:
    void prepare(float s) override {
        sr = s; d[0].resize(int(sr * 4.5f)); d[1].resize(int(sr * 4.5f));
        time.setTime(sr, 0.1f); time.reset(sr * 0.25f);
    }
    void reset() override { d[0].clear(); d[1].clear(); tone[0].reset(); tone[1].reset(); }
    void process(float* L, float* R, int n, const float* p, const EffectContext& ctx) override {
        using namespace DelP;
        static const float beats[] = { 1.f, 0.5f, 0.75f, 0.25f, 2.f / 3.f, 1.f / 3.f, 2.f };
        int ti = std::clamp(int(p[Time]), 0, 6);
        time.target = std::min(float(sr * 4.4f), float(60.0 / ctx.bpm) * beats[ti] * sr);
        float fb = p[Feedback], mix = p[Mix];
        bool pp = p[PingPong] >= 0.5f;
        tone[0].set(sr, p[Tone], 0.f); tone[1].set(sr, p[Tone], 0.f);
        for (int i = 0; i < n; ++i) {
            float t = time.next();
            float yl = d[0].read(t), yr = d[1].read(t);
            float fl = tone[0].process(yl), fr = tone[1].process(yr);
            if (pp) {
                float mono = (L[i] + R[i]) * 0.5f;
                d[0].push(mono + fr * fb);
                d[1].push(fl * fb);
            } else {
                d[0].push(L[i] + fl * fb);
                d[1].push(R[i] + fr * fb);
            }
            L[i] += yl * mix;
            R[i] += yr * mix;
        }
    }
};

// ---------------------------------------------------------------------------
// Saturation : douce (tanh), dure (écrêtage), lampe (asymétrique), bitcrush
// ---------------------------------------------------------------------------
class SaturationEffect : public Effect {
    float sr = 48000;
    Svf tone[2];
    float hold[2] = { 0, 0 };
    int holdCount = 0;
public:
    void prepare(float s) override { sr = s; }
    void reset() override { tone[0].reset(); tone[1].reset(); }
    void process(float* L, float* R, int n, const float* p, const EffectContext&) override {
        using namespace SatP;
        int type = int(p[Type]);
        float drive = 1.f + p[Drive] * 24.f;
        float out = dbToGain(p[Output]), mix = p[Mix];
        float comp = 1.f / std::sqrt(drive);
        tone[0].set(sr, p[Tone], 0); tone[1].set(sr, p[Tone], 0);
        int crushStep = 1 + int(p[Drive] * 30.f);
        float bits = 16.f - p[Drive] * 12.f, q = std::pow(2.f, bits);
        for (int i = 0; i < n; ++i) {
            float* s[2] = { &L[i], &R[i] };
            if (type == 3 && holdCount++ % crushStep == 0) { hold[0] = L[i]; hold[1] = R[i]; }
            for (int c = 0; c < 2; ++c) {
                float x = *s[c], y;
                switch (type) {
                case 1: y = std::clamp(x * drive, -1.f, 1.f) * (comp + 0.3f); break;
                case 2: { float v = x * drive; y = (v >= 0 ? std::tanh(v) : std::tanh(v * 0.7f) / 0.7f * 0.8f) * (comp + 0.3f); break; }
                case 3: y = std::round(hold[c] * q) / q; break;
                default: y = std::tanh(x * drive) * (comp + 0.3f); break;
                }
                y = tone[c].process(y);
                *s[c] = (x * (1 - mix) + y * mix) * out;
            }
        }
    }
};

// ---------------------------------------------------------------------------
// Filtre résonant (idéal pour les montées automatisées)
// ---------------------------------------------------------------------------
class FilterEffect : public Effect {
    float sr = 48000;
    Svf f[2];
    Smoothed freq;
public:
    void prepare(float s) override { sr = s; freq.setTime(sr, 0.01f); freq.reset(20000); }
    void reset() override { f[0].reset(); f[1].reset(); }
    void process(float* L, float* R, int n, const float* p, const EffectContext&) override {
        using namespace FiltP;
        int mode = int(p[Type]);
        freq.target = p[Freq];
        float mix = p[Mix];
        for (int i = 0; i < n; i += 16) {
            int m = std::min(16, n - i);
            float fr = 0; for (int k = 0; k < m; ++k) fr = freq.next();
            f[0].set(sr, fr, p[Resonance]); f[1].set(sr, fr, p[Resonance]);
            for (int k = i; k < i + m; ++k) {
                L[k] = L[k] * (1 - mix) + f[0].process(L[k], mode) * mix;
                R[k] = R[k] * (1 - mix) + f[1].process(R[k], mode) * mix;
            }
        }
    }
};

// ---------------------------------------------------------------------------
// Limiteur à anticipation (5 ms) pour le master
// ---------------------------------------------------------------------------
class LimiterEffect : public Effect {
    float sr = 48000, env = 1.f, gr = 0;
    DelayLine d[2];
    int look = 240;
    std::vector<float> peakBuf;
    int peakPos = 0;
public:
    void prepare(float s) override {
        sr = s; look = int(sr * 0.005f);
        d[0].resize(look + 4); d[1].resize(look + 4);
        peakBuf.assign(size_t(look), 0.f); peakPos = 0; env = 1;
    }
    void reset() override { d[0].clear(); d[1].clear(); std::fill(peakBuf.begin(), peakBuf.end(), 0.f); env = 1; }
    float gainReductionDb() const override { return gr; }
    void process(float* L, float* R, int n, const float* p, const EffectContext&) override {
        using namespace LimP;
        float in = dbToGain(p[Gain]), ceil = dbToGain(p[Ceiling]);
        float rel = std::exp(-1.f / (sr * p[Release] * 0.001f));
        float attack = std::exp(-1.f / (sr * 0.0015f));
        float minG = 1;
        for (int i = 0; i < n; ++i) {
            float l = L[i] * in, r = R[i] * in;
            peakBuf[size_t(peakPos)] = std::max(std::abs(l), std::abs(r));
            peakPos = (peakPos + 1) % look;
            float peak = *std::max_element(peakBuf.begin(), peakBuf.end());
            float target = peak > ceil ? ceil / peak : 1.f;
            env = target < env ? target + (env - target) * attack : target + (env - target) * rel;
            d[0].push(l); d[1].push(r);
            float g = env;
            L[i] = std::clamp(d[0].read(float(look)) * g, -ceil, ceil);
            R[i] = std::clamp(d[1].read(float(look)) * g, -ceil, ceil);
            minG = std::min(minG, g);
        }
        gr = -gainToDb(minG);
    }
};

// ---------------------------------------------------------------------------
// Chorus stéréo (deux lignes modulées en quadrature)
// ---------------------------------------------------------------------------
class ChorusEffect : public Effect {
    float sr = 48000;
    DelayLine d[2];
    double ph = 0;
public:
    void prepare(float s) override { sr = s; d[0].resize(int(sr * 0.05f)); d[1].resize(int(sr * 0.05f)); }
    void reset() override { d[0].clear(); d[1].clear(); }
    void process(float* L, float* R, int n, const float* p, const EffectContext&) override {
        using namespace ChoP;
        double inc = p[Rate] / sr;
        float base = 0.012f * sr, depth = p[Depth] * 0.006f * sr, mix = p[Mix];
        for (int i = 0; i < n; ++i) {
            float ml = std::sin(float(ph) * TWO_PI), mr = std::cos(float(ph) * TWO_PI);
            ph += inc; if (ph >= 1) ph -= 1;
            d[0].push(L[i]); d[1].push(R[i]);
            float wl = d[0].read(base + ml * depth), wr = d[1].read(base + mr * depth);
            L[i] = L[i] * (1 - mix * 0.5f) + wl * mix;
            R[i] = R[i] * (1 - mix * 0.5f) + wr * mix;
        }
    }
};

std::unique_ptr<Effect> createEffect(EffectType t) {
    switch (t) {
    case EffectType::EQ: return std::make_unique<EqEffect>();
    case EffectType::Compressor: return std::make_unique<CompressorEffect>();
    case EffectType::Reverb: return std::make_unique<ReverbEffect>();
    case EffectType::Delay: return std::make_unique<DelayEffect>();
    case EffectType::Saturation: return std::make_unique<SaturationEffect>();
    case EffectType::Filter: return std::make_unique<FilterEffect>();
    case EffectType::Limiter: return std::make_unique<LimiterEffect>();
    case EffectType::Chorus: return std::make_unique<ChorusEffect>();
    default: return nullptr;
    }
}

} // namespace halfstar::dsp

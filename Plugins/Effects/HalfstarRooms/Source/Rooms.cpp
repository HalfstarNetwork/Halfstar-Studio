// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Rooms — VST3 plugin built with the Halfstar Plugin Kit: real places, by convolution.
#include "Places.h"
#include "halfstar/kit/Convolver.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace RoomP { enum { Place, Size, Decay, Distance, Brightness, PreDelay, LowCut, HighCut, Width, Duck, Mix, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = [] {
        std::vector<std::string> names;
        for (const auto& p : places::PLACES) names.push_back(p.name);
        return ParamTable {
            C("Place", names, 3, "Place"),
            P("Size", 0.5f, 2, 1, Kind::Log, "%", "Place"),
            P("Decay", 0.25f, 3, 1, Kind::Log, "%", "Place"),
            P("Distance", 0, 1, 0.5f, Kind::Linear, "%", "Place"),
            P("Brightness", 0, 1, 0.5f, Kind::Linear, "%", "Place"),
            P("Pre-delay", 0, 200, 0, Kind::Linear, "ms", "Sound"),
            P("Low cut", 20, 1000, 120, Kind::Log, "Hz", "Sound"),
            P("High cut", 1000, 20000, 14000, Kind::Log, "Hz", "Sound"),
            P("Width", 0, 1.5f, 1, Kind::Linear, "%", "Sound"),
            P("Duck", 0, 1, 0, Kind::Linear, "%", "Output"),
            P("Mix", 0, 1, 0.25f, Kind::Linear, "%", "Output"),
        };
    }();
    return t;
}

static places::Shape shapeOf(const float* p) {
    using namespace RoomP;
    return { int(p[Place]), p[Size], p[Decay], p[Distance], p[Brightness] };
}

// Responses are computed by a thread of its own. They go to the audio thread through `ready`, and come
// back through `old` to be deleted: the audio thread never waits, allocates or deletes
class Workshop {
public:
    ~Workshop() {
        m_quit = true;
        wake();
        if (m_thread.joinable()) m_thread.join();
        delete m_ready.load();
        delete m_old.load();
    }
    void prepare(float sr) {
        std::lock_guard g(m_mutex);
        m_sr = sr;
        delete m_ready.exchange(nullptr);
        m_made.reset();
        if (!m_thread.joinable()) m_thread = std::thread([this] { run(); });
    }
    std::unique_ptr<Impulse> makeNow(const places::Shape& s) {     // exports, and the first one
        std::lock_guard g(m_mutex);
        delete m_ready.exchange(nullptr);
        want(s);
        m_made = key(s);
        return make(s);
    }
    void setRecording(const kit::Sound& sound) {
        std::lock_guard g(m_mutex);
        m_own.sampleRate = sound.sampleRate;
        const int n = std::min(sound.samples, int(sound.sampleRate * places::LONGEST * 2));
        m_own.side[0].assign(sound.left, sound.left + n);
        m_own.side[1].assign(sound.right, sound.right + n);
        ++m_recording;
        wake();
    }
    int recording() const { return m_recording; }      // changes with the file
    // --- Audio thread ---
    void ask(const places::Shape& s) {
        want(s);
        wake();
    }
    Impulse* take() { return m_old.load() ? nullptr : m_ready.exchange(nullptr); }
    void giveBack(Impulse* i) { m_old = i; wake(); }        // after take(): there is room for one

private:
    void want(const places::Shape& s) { m_place = s.place; m_size = s.size; m_decay = s.decay; m_distance = s.distance; m_brightness = s.brightness; }
    void wake() { ++m_calls; m_calls.notify_one(); }
    using Key = std::pair<places::Shape, int>;
    Key key(const places::Shape& s) const { return { s, places::isOwn(s) ? m_recording.load() : 0 }; }
    std::unique_ptr<Impulse> make(const places::Shape& s) const {
        const auto r = places::respond(s, m_sr, m_own);
        return std::make_unique<Impulse>(r.side[0].data(), r.side[1].data(), r.samples());
    }
    void run() {
        for (int seen = 0; !m_quit;) {
            m_calls.wait(seen);
            seen = m_calls;
            delete m_old.exchange(nullptr);
            std::lock_guard g(m_mutex);
            const places::Shape s { m_place, m_size, m_decay, m_distance, m_brightness };
            if (m_quit || m_place < 0 || m_made == key(s)) continue;
            m_made = key(s);
            delete m_ready.exchange(make(s).release());
        }
    }
    std::mutex m_mutex;         // m_made, m_own, m_sr: never taken by the audio thread while it plays live
    std::optional<Key> m_made;
    places::Recording m_own;
    std::atomic<int> m_recording { 0 };
    float m_sr = 48000;
    std::atomic<int> m_calls { 0 }, m_place { -1 };
    std::atomic<float> m_size { 1 }, m_decay { 1 }, m_distance { 0.5f }, m_brightness { 0.5f };
    std::atomic<Impulse*> m_ready { nullptr }, m_old { nullptr };
    std::atomic<bool> m_quit { false };
    std::thread m_thread;
};

class Rooms : public kit::Processor {
    static constexpr int BLOCK = 64;
    Workshop workshop;
    std::unique_ptr<Impulse> now, next;
    Convolver convolver;
    places::Shape asked;
    int heardRecording = 0;                 // by the last export
    DelayLine before[2];
    Biquad lowCut, highCut;
    float sr = 48000, lastLow = -1, lastHigh = -1, heard = 0;
    Smoothed wait, width, mix, duck;
    bool silent = true, first = true;       // nothing has been played since the last reset

    void follow(const places::Shape& s, bool offline) {
        if (offline) {
            const int recording = places::isOwn(s) ? workshop.recording() : 0;
            if (!(s == asked) || recording != heardRecording || silent) {
                if (silent) { convolver.reset(); settle(); }
                if (next) return;           // the last change first
                asked = s;
                heardRecording = recording;
                auto made = workshop.makeNow(s);
                if (silent) { now = std::move(made); convolver.start(now.get()); }
                else { next = std::move(made); convolver.change(next.get()); }
            }
            return;
        }
        if (!(s == asked)) { asked = s; workshop.ask(s); }
        if (!next) if (Impulse* i = workshop.take()) { next.reset(i); convolver.change(i); }
    }
    // The response that was replaced goes back to the workshop
    void settle(bool offline = true) {
        if (!next || convolver.current() != next.get()) return;
        std::swap(now, next);
        if (offline) next.reset(); else workshop.giveBack(next.release());
    }

public:
    void prepare(float s) override {
        sr = s;
        workshop.prepare(sr);
        for (auto& d : before) d.resize(int(sr * 0.21f) + 4);
        next.reset();
        asked = {};
        now = workshop.makeNow(asked);
        convolver.start(now.get());
        convolver.prepare(int(places::LONGEST * sr) + 64);
        lastLow = lastHigh = -1;
        wait.setTime(sr, 0.08f);
        for (Smoothed* v : { &width, &mix, &duck }) v->setTime(sr, 0.02f);
        reset();
    }
    void setSound(const kit::Sound& sound) override { workshop.setRecording(sound); }
    void reset() override {
        convolver.reset();
        settle();
        for (auto& d : before) d.clear();
        lowCut.reset();
        highCut.reset();
        heard = 0;
        silent = first = true;
    }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext& ctx, const kit::NoteEvent*, int) override {
        using namespace RoomP;
        follow(shapeOf(p), ctx.offline);
        silent = false;
        if (p[LowCut] != lastLow) { lastLow = p[LowCut]; lowCut.set(Biquad::HighPass, sr, lastLow, 0.7071f); }
        if (p[HighCut] != lastHigh) { lastHigh = p[HighCut]; highCut.set(Biquad::LowPass, sr, lastHigh, 0.7071f); }
        wait.target = 1 + p[PreDelay] * 0.001f * sr;
        width.target = p[Width];
        mix.target = p[Mix];
        duck.target = p[Duck];
        if (first) { for (Smoothed* v : { &wait, &width, &mix, &duck }) v->reset(v->target); first = false; }
        const float up = std::exp(-1 / (0.004f * sr)), down = std::exp(-1 / (0.22f * sr));
        float in[2][BLOCK], wet[2][BLOCK];
        for (int at = 0; at < n; at += BLOCK) {
            const int count = std::min(BLOCK, n - at);
            for (int i = 0; i < count; ++i) {
                before[0].push(L[at + i]);
                before[1].push(R[at + i]);
                const float d = wait.next();
                in[0][i] = before[0].read(d);
                in[1][i] = before[1].read(d);
            }
            convolver.process(in[0], in[1], wet[0], wet[1], count);
            for (int i = 0; i < count; ++i) {
                float& l = L[at + i];
                float& r = R[at + i];
                // The room steps back while the sound is there, and returns when it stops
                const float level = std::max(std::abs(l), std::abs(r));
                heard = level + (heard - level) * (level > heard ? up : down);
                const float back = 1 / (1 + duck.next() * 14 * heard);
                float a = highCut.process(lowCut.process(wet[0][i], 0), 0), b = highCut.process(lowCut.process(wet[1][i], 1), 1);
                const float middle = (a + b) * 0.5f, side = (a - b) * 0.5f * width.next();
                const float m = mix.next(), g = m * back;
                l = l * (1 - m) + (middle + side) * g;
                r = r * (1 - m) + (middle - side) * g;
            }
        }
        settle(ctx.offline);
    }
};

// The level as it dies, 60 dB from top to bottom; then how long that takes, in tens of seconds
static bool picture(int which, const float* p, const kit::Sound& sound, float* out, int n) {
    if (which < 0 || which > 1 || n < 1) return false;
    places::Recording own;
    if (sound.samples > 0) own = { { std::vector<float>(sound.left, sound.left + sound.samples), std::vector<float>(sound.right, sound.right + sound.samples) }, sound.sampleRate };
    const float rate = places::isOwn(shapeOf(p)) ? own.sampleRate : 12000;
    const auto r = places::respond(shapeOf(p), rate, own);
    const auto at = [&](int i) { return std::max(std::abs(r.side[0][size_t(i)]), std::abs(r.side[1][size_t(i)])); };
    float most = 1e-9f;
    for (int i = 0; i < r.samples(); ++i) most = std::max(most, at(i));
    int end = r.samples();
    while (end > 1 && at(end - 1) < most * 0.001f) --end;
    if (which == 1) { std::fill_n(out, n, float(end) / rate / 10); return true; }
    for (int i = 0; i < n; ++i) {
        float peak = 1e-9f;
        const int from = int(int64_t(end) * i / n), to = std::max(from + 1, int(int64_t(end) * (i + 1) / n));
        for (int k = from; k < to; ++k) peak = std::max(peak, at(k));
        out[i] = std::max(0.f, 1 + 20 * std::log10(peak / most) / 60);
    }
    return true;
}

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Rooms", "Fx|Reverb", { 0xF61884EA, 0x9A08ACCA, 0xD9F93E40, 0x4C322992 }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Rooms()); }, halfstar::plugins::picture } })

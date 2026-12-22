#include "RoughMix.h"
#include "App.h"
#include "Pads.h"
#include "Params.h"

#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace halfstar::roughmix {

float faderDb(float volume) { return 20 * std::log10(std::max(1e-5f, dsp::faderGain(volume))); }
float volumeOf(float db) { return std::clamp(std::sqrt(std::pow(10.f, db / 20) / dsp::faderGain(1.f)), 0.f, 1.f); }

Role roleOf(const Track& t) {
    if (pads::is(t)) return Role::Kit;
    if (t.type == InstrumentType::Bass808 && t.isInstrument()) return Role::Bass;
    const auto has = [&](const char* words) { return t.name.contains(QRegularExpression(QString::fromUtf8(words), QRegularExpression::CaseInsensitiveOption)); };
    if (has("vocal|voice|voix|\\bvox|chant|\\bsing|\\brap\\b|adlib|chorus|choeur")) return Role::Voice;
    // A loop has all of its drums; "Drum pad" and "Snare" do not
    if (has("drum ?(loop|bus|kit)|\\bdrums\\b|\\bbreak|\\bbeat|batterie|\\bkit\\b")) return Role::Kit;
    if (has("808|\\bsub\\b|bass|basse|reese|log drum")) return Role::Bass;
    const QString drum = pads::role(t.name);
    if (drum == QLatin1String("kick")) return Role::Kick;
    if (drum == QLatin1String("snare") || drum == QLatin1String("rim")) return Role::Snare;
    if (drum == QLatin1String("clap")) return Role::Clap;
    if (drum == QLatin1String("hat") || drum == QLatin1String("openhat")) return Role::Hat;
    if (drum == QLatin1String("shaker")) return Role::Shaker;
    if (has("crash|cymbal|\\bride\\b")) return Role::Hat;
    if (drum == QLatin1String("perc")) return Role::Percussion;
    if (has("\\bfx\\b|riser|impact|sweep|noise|atmos|ambien|texture|vinyl|rain|foley")) return Role::Effect;
    if (has("\\bpad|string|choir|drone|violin|cello")) return Role::Pad;
    if (has("lead|melod|mélod|hook|solo|flute|trumpet|sax")) return Role::Lead;
    if (has("key|piano|organ|chord|guitar|pluck|arp|bell|synth|rhodes|harp|marimba")) return Role::Keys;
    return Role::Other;
}

// Loudness of each kind of track in a mix that leaves room for the master. LUFS measure what goes on;
// a short hit says less than it seems, which is why hats are so low here
static float target(Role r) {
    switch (r) {
    case Role::Voice: return -17;
    case Role::Kick: return -18;
    case Role::Kit: return -17;
    case Role::Bass: return -19;
    case Role::Snare: return -20;
    case Role::Clap: return -21;
    case Role::Hat: return -29;
    case Role::Shaker: return -31;
    case Role::Percussion: return -27;
    case Role::Lead: return -23;
    case Role::Keys: return -24;
    case Role::Pad: return -27;
    case Role::Effect: return -29;
    default: return -24;
    }
}

std::map<int, float> place(const std::vector<Heard>& tracks) {
    constexpr float HIGHEST = 1.5f, LOWEST = -40.f;        // decibels: there is still room above
    std::map<Role, int> alike;
    for (const Heard& h : tracks) ++alike[h.role];
    std::map<int, float> out;
    float top = -100;
    for (const Heard& h : tracks) {
        // Three synths that play together are not three times as loud as one
        const float share = 5 * std::log10(float(alike[h.role]));
        const float db = h.fader + target(h.role) - share - h.loudness;
        out[h.track] = db;
        top = std::max(top, db);
    }
    const float down = std::max(0.f, top - HIGHEST);
    for (auto& [id, db] : out) db = std::max(LOWEST, db - down);
    return out;
}

// One listening: what the faders should be now
static bool listen(const std::function<bool(double)>& progress, QString* error, std::map<int, float>& out) {
    auto& a = App::get();
    std::vector<TrackMeasure> heard;
    AudioEngine::ExportOptions o;
    o.tailSeconds = 0;
    o.measures = &heard;
    if (!a.engine().exportSong(o, progress, error)) return false;
    auto g = a.project().lock();
    const Project& p = a.project();
    std::vector<Heard> tracks;
    for (size_t i = 0; i < p.tracks.size() && i + 1 < heard.size(); ++i) {
        const Track& t = p.tracks[i];
        const float lufs = heard[i + 1].loudness.integrated();
        const QString fader = QStringLiteral("tr/%1/vol").arg(t.id);
        const bool automated = std::any_of(p.clips.begin(), p.clips.end(), [&](const Clip& c) { return c.type == ClipType::Automation && c.paramId == fader; });
        // A bus carries the sum of what goes through it: its tracks are set, not itself
        if (t.kind == TrackKind::Bus || t.muted || automated || t.output == NO_OUTPUT || lufs < -65 || faderDb(t.volume) < -50) continue;
        tracks.push_back({ t.id, roleOf(t), lufs, faderDb(t.volume) });
    }
    out = place(tracks);
    return true;
}

int apply(const std::function<bool(double)>& progress, QString* error) {
    auto& a = App::get();
    std::map<int, float> before;
    int passes = 1;
    {
        // A bass that ducks under the kick changes when the kick moves: it is listened to again
        auto g = a.project().lock();
        for (const Track& t : a.project().tracks) {
            before[t.id] = t.volume;
            for (const EffectSlot& e : t.effects) if (const int s = sidechainParam(e.type); !e.bypass && s >= 0 && size_t(s) < e.params.size() && e.params[size_t(s)] > 0) passes = 3;
        }
    }
    for (int pass = 0; pass < passes; ++pass) {
        std::map<int, float> faders;
        const bool ok = listen([&](double done) { return !progress || progress((pass + done) / passes); }, error, faders);
        auto g = a.project().lock();
        for (Track& t : a.project().tracks) {
            if (!ok) { if (before.count(t.id)) t.volume = before[t.id]; }
            else if (const auto it = faders.find(t.id); it != faders.end()) t.volume = volumeOf(it->second);
        }
        if (!ok) return -1;
    }
    auto g = a.project().lock();
    int moved = 0;
    for (const Track& t : a.project().tracks) moved += before.count(t.id) && std::abs(t.volume - before[t.id]) > 0.002f;
    return moved;
}

} // namespace halfstar::roughmix

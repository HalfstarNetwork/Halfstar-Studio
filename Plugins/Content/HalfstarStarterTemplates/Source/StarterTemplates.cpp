// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Starter Templates — ready-to-play projects sorted by category and genre.
//
// Each template is a short recipe: tempo, key, drum rows (from a sound library
// plugin), a chord progression played in a given style, a bass line and a few
// mixer effects. Sounds and presets are looked up by name in the enabled
// content plugins, so a template still opens (with fewer sounds) when one of
// them is turned off.
#include "core/Extensions.h"
#include "core/PluginManager.h"
#include "core/Presets.h"

#include <QDir>
#include <QFileInfo>

namespace halfstar {

namespace {

// Path of a sound from a library plugin (any enabled library as a fallback)
QString sound(const QString& library, const QString& file) {
    auto& pm = PluginManager::instance();
    if (const auto* p = pm.find(library); p && p->enabled) {
        const QString path = QDir(p->contentDir(QStringLiteral("Sounds"))).filePath(file);
        if (QFileInfo::exists(path)) return path;
    }
    for (const auto* p : pm.providers(QStringLiteral("sounds"))) {
        const QString path = QDir(p->contentDir(QStringLiteral("Sounds"))).filePath(file);
        if (QFileInfo::exists(path)) return path;
    }
    return {};
}

struct Drum {
    QString name, file;
    std::vector<int> steps;
    float velocity = 0.85f;
    float volume = 0.8f;
    std::vector<int> rolls = {};   // steps played as triplet rolls
    bool accent = false;           // louder on the beat
    bool cut = false;              // "cut itself" (long samples)
    int noteLength = 1;            // in steps
};

enum class Keys { Arp, Block, Stabs, Pad, None };
enum class Bass { B808, Synth, Offbeat, Rolling, None };

struct Recipe {
    QString id, name, category, genre, description;
    double bpm = 120;
    int root = 9;
    ScaleType scale = ScaleType::Minor;
    float swing = 0.f;
    QString kit;
    std::vector<Drum> drums;
    Keys keys = Keys::Arp;
    QString keysPreset;
    std::vector<int> keysHits = { 0 };   // Stabs/Block: steps in each bar
    int keysLength = 2;                  // Stabs/Block: length in steps
    std::vector<std::vector<int>> chords; // 4 bars
    std::vector<int> roots;              // 4 bars (bass notes)
    Bass bass = Bass::B808;
    QString bassPreset;
    bool slide = false;
    bool sidechain = true;               // bass ducks under the kick
    QString keysReverb;                  // reverb preset on the keys track ("" = none)
    QString keysDelay;
    std::vector<QString> tags;
};

constexpr int step(int s) { return s * TICKS_PER_STEP; }

void build(Project& p, const Recipe& r) {
    p.clear();
    p.title = QStringLiteral("New project");
    p.bpm = r.bpm;
    p.scaleRoot = r.root;
    p.scale = r.scale;

    // ----- Drums
    std::vector<std::pair<int, const Drum*>> drumIds;
    for (const auto& d : r.drums) {
        Channel& c = p.addChannel(InstrumentType::Sampler, d.name);
        c.samplePath = sound(r.kit, d.file);
        c.volume = d.volume;
        if (d.cut) c.params[SamplerP::CutItself] = 1;
        drumIds.push_back({ c.id, &d });
    }
    int kickTrack = -1;
    for (auto& [id, d] : drumIds)
        if (d->name.startsWith(QStringLiteral("Kick"))) { kickTrack = p.channel(id)->mixerTrack; break; }

    // ----- Instruments (ids only: the vectors grow)
    int keys = 0, bass = 0;
    if (r.keys != Keys::None) {
        Channel& c = p.addChannel(InstrumentType::Synth, r.keys == Keys::Pad ? QStringLiteral("Pad") : QStringLiteral("Keys"));
        presets::applyNamed(QStringLiteral("Synth"), r.keysPreset, c.params);
        c.volume = 0.62f;
        keys = c.id;
    }
    if (r.bass == Bass::B808) {
        Channel& c = p.addChannel(InstrumentType::Bass808, QStringLiteral("808"));
        if (!r.bassPreset.isEmpty()) presets::applyNamed(QStringLiteral("808"), r.bassPreset, c.params);
        bass = c.id;
    } else if (r.bass != Bass::None) {
        Channel& c = p.addChannel(InstrumentType::Synth, QStringLiteral("Bass"));
        presets::applyNamed(QStringLiteral("Synth"), r.bassPreset.isEmpty() ? QStringLiteral("Synth bass") : r.bassPreset, c.params);
        c.volume = 0.7f;
        bass = c.id;
    }

    // ----- Drum pattern (1 bar)
    const int drumsId = p.patterns.front().id;
    {
        Pattern& pat = p.patterns.front();
        pat.name = QStringLiteral("Drums");
        pat.swing = r.swing;
        for (auto& [id, d] : drumIds)
            for (int s : d->steps) {
                Note n { step(s), d->noteLength * TICKS_PER_STEP, 60, d->velocity, 1, false };
                if (d->accent) n.velocity = s % 4 == 0 ? std::min(1.f, d->velocity + 0.15f) : d->velocity - 0.12f;
                if (std::find(d->rolls.begin(), d->rolls.end(), s) != d->rolls.end()) n.roll = 3;
                pat.notes[id].push_back(n);
            }
    }

    // ----- Harmony pattern (4 bars)
    int musicId = 0;
    if (keys || bass) {
        Pattern& m = p.addPattern();
        musicId = m.id;
        m.name = bass && keys ? QStringLiteral("Chords + bass") : (keys ? QStringLiteral("Chords") : QStringLiteral("Bass"));
        m.lengthSteps = 64;
        m.swing = r.swing;
        for (int bar = 0; bar < 4; ++bar) {
            const auto& chord = r.chords[size_t(bar) % r.chords.size()];
            const int t0 = bar * TICKS_PER_BAR;
            if (keys) {
                auto& kn = m.notes[keys];
                switch (r.keys) {
                case Keys::Arp:
                    for (int i = 0; i < 8; ++i)
                        kn.push_back({ t0 + i * 2 * TICKS_PER_STEP, 2 * TICKS_PER_STEP,
                                       chord[size_t(i) % chord.size()] + (i >= 3 && i < 6 ? 12 : 0), 0.7f, 1, false });
                    break;
                case Keys::Block:
                case Keys::Stabs:
                    for (int h : r.keysHits)
                        for (int k : chord) kn.push_back({ t0 + step(h), r.keysLength * TICKS_PER_STEP, k, 0.7f, 1, false });
                    break;
                case Keys::Pad:
                    for (int k : chord) kn.push_back({ t0, TICKS_PER_BAR, k, 0.65f, 1, false });
                    break;
                case Keys::None: break;
                }
            }
            if (bass) {
                auto& bn = m.notes[bass];
                const int root = r.roots[size_t(bar) % r.roots.size()];
                switch (r.bass) {
                case Bass::B808:
                    bn.push_back({ t0, 6 * TICKS_PER_STEP, root, 0.9f, 1, false });
                    bn.push_back({ t0 + step(7), 3 * TICKS_PER_STEP, root, 0.85f, 1, false });
                    bn.push_back({ t0 + step(10), 6 * TICKS_PER_STEP, r.slide ? root + 7 : root + 12, 0.85f, 1, r.slide || bar % 2 == 1 });
                    break;
                case Bass::Synth:
                    bn.push_back({ t0, 7 * TICKS_PER_STEP, root, 0.85f, 1, false });
                    bn.push_back({ t0 + step(8), 3 * TICKS_PER_STEP, root, 0.8f, 1, false });
                    bn.push_back({ t0 + step(11), 5 * TICKS_PER_STEP, root + 7, 0.75f, 1, false });
                    break;
                case Bass::Offbeat:
                    for (int s : { 2, 6, 10, 14 }) bn.push_back({ t0 + step(s), 2 * TICKS_PER_STEP, root, 0.85f, 1, false });
                    break;
                case Bass::Rolling:
                    for (int s = 0; s < 16; ++s)
                        if (s % 4 != 0) bn.push_back({ t0 + step(s), TICKS_PER_STEP, root, s % 4 == 2 ? 0.85f : 0.65f, 1, false });
                    break;
                case Bass::None: break;
                }
            }
        }
    }

    // ----- Mixer
    auto addFx = [&p](int channelId, EffectType type, const QString& preset) {
        EffectSlot fx;
        fx.uid = p.newId();
        fx.type = type;
        fx.params = defaultValues(effectParams(type));
        if (!preset.isEmpty()) presets::applyNamed(effectName(type), preset, fx.params);
        p.mixer[size_t(p.channel(channelId)->mixerTrack)].effects.push_back(fx);
        return fx.uid;
    };
    if (keys && !r.keysReverb.isEmpty()) {
        // Shared reverb on a bus (the last insert): keys and snare/clap are sent to it
        const int bus = int(p.mixer.size()) - 1;
        MixerTrack& b = p.mixer[size_t(bus)];
        b.name = QStringLiteral("Reverb");
        EffectSlot rev;
        rev.uid = p.newId();
        rev.type = EffectType::Reverb;
        rev.params = defaultValues(effectParams(EffectType::Reverb));
        presets::applyNamed(effectName(EffectType::Reverb), r.keysReverb, rev.params);
        rev.params[RevP::Mix] = 1.f; // fully wet on a bus
        b.effects.push_back(rev);
        p.mixer[size_t(p.channel(keys)->mixerTrack)].sends.push_back({ bus, 0.35f });
        for (auto& [id, d] : drumIds)
            if (d->name == QStringLiteral("Clap") || d->name == QStringLiteral("Snare") || d->name == QStringLiteral("Snap"))
                p.mixer[size_t(p.channel(id)->mixerTrack)].sends.push_back({ bus, 0.15f });
    }
    if (keys && !r.keysDelay.isEmpty()) addFx(keys, EffectType::Delay, r.keysDelay);
    if (bass && r.sidechain && kickTrack > 0) {
        // Classic pumping low end: the bass ducks under the kick
        EffectSlot comp;
        comp.uid = p.newId();
        comp.type = EffectType::Compressor;
        comp.params = defaultValues(effectParams(EffectType::Compressor));
        comp.params[CompP::Threshold] = -24;
        comp.params[CompP::Ratio] = 6;
        comp.params[CompP::Release] = 90;
        comp.params[CompP::Sidechain] = float(kickTrack);
        p.mixer[size_t(p.channel(bass)->mixerTrack)].effects.push_back(comp);
    }

    // ----- Arrangement: 8 bars
    p.lanes[0].name = QStringLiteral("Drums");
    p.lanes[1].name = musicId ? p.pattern(musicId)->name : QStringLiteral("Music");
    p.lanes[2].name = QStringLiteral("Vocals");
    p.lanes[2].mixerTrack = p.firstFreeMixerTrack();
    p.mixer[size_t(p.lanes[2].mixerTrack)].name = QStringLiteral("Vocals");
    if (!r.drums.empty())
        for (int bar = 0; bar < 8; ++bar) {
            Clip c; c.id = p.newId(); c.type = ClipType::Pattern; c.lane = 0; c.patternId = drumsId;
            c.start = bar * TICKS_PER_BAR; c.length = TICKS_PER_BAR;
            p.clips.push_back(c);
        }
    if (musicId)
        for (int i = 0; i < 2; ++i) {
            Clip c; c.id = p.newId(); c.type = ClipType::Pattern; c.lane = 1; c.patternId = musicId;
            c.start = i * 4 * TICKS_PER_BAR; c.length = 4 * TICKS_PER_BAR;
            p.clips.push_back(c);
        }
    p.tags = QStringList(r.tags.begin(), r.tags.end());
    ++p.structureVersion;
}

std::vector<int> range(int from, int to, int by) {
    std::vector<int> v;
    for (int s = from; s < to; s += by) v.push_back(s);
    return v;
}

std::vector<Recipe> recipes() {
    const QString hiphop = QStringLiteral("HalfstarHipHopKit"), electronic = QStringLiteral("HalfstarElectronicKit"),
                  pop = QStringLiteral("HalfstarPopKit"), lofi = QStringLiteral("HalfstarLofiKit"),
                  ambient = QStringLiteral("HalfstarAmbientTextures");
    const QString beats = QStringLiteral("Beats"), electro = QStringLiteral("Electronic"), songs = QStringLiteral("Songs"),
                  chill = QStringLiteral("Chill");
    std::vector<Recipe> list;

    // ===== Beats
    {
        Recipe r;
        r.id = "halfstar.trap"; r.name = "Trap"; r.category = beats; r.genre = "Hip-hop";
        r.description = "140 BPM · rolling hats, 808 and a pluck melody";
        r.bpm = 140; r.root = 9; r.scale = ScaleType::Minor; r.kit = hiphop;
        r.drums = { { "Kick", "Kick.wav", { 0, 7, 10 }, 0.92f, 0.85f },
                    { "Clap", "Clap.wav", { 8 }, 0.86f },
                    { "Hi-hat", "Closed Hat.wav", range(0, 16, 2), 0.7f, 0.58f, { 14 }, true },
                    { "Open hat", "Open Hat.wav", { 6 }, 0.6f, 0.55f } };
        r.keys = Keys::Arp; r.keysPreset = "Pluck";
        r.chords = { { 57, 60, 64 }, { 53, 57, 60 }, { 48, 52, 55 }, { 55, 59, 62 } };
        r.roots = { 33, 29, 36, 31 };
        r.bass = Bass::B808; r.bassPreset = "Clean 808";
        r.keysReverb = "Vocal plate";
        r.tags = { "Trap" };
        list.push_back(r);
    }
    {
        Recipe r;
        r.id = "halfstar.drill"; r.name = "Drill"; r.category = beats; r.genre = "Hip-hop";
        r.description = "142 BPM · sliding 808, triplet hats, dark keys";
        r.bpm = 142; r.root = 4; r.scale = ScaleType::Minor; r.kit = hiphop;
        r.drums = { { "Kick", "Kick.wav", { 0, 10 }, 0.92f, 0.85f },
                    { "Clap", "Clap.wav", { 8 }, 0.86f },
                    { "Hi-hat", "Closed Hat.wav", { 0, 3, 6, 8, 11, 14 }, 0.7f, 0.58f, { 3, 11 }, true },
                    { "Perc", "Perc.wav", { 13 }, 0.7f, 0.6f } };
        r.keys = Keys::Arp; r.keysPreset = "Bell";
        r.chords = { { 52, 55, 59 }, { 48, 52, 55 }, { 50, 53, 57 }, { 47, 50, 54 } };
        r.roots = { 28, 24, 26, 23 };
        r.bass = Bass::B808; r.bassPreset = "Drill 808 (glide)"; r.slide = true;
        r.keysReverb = "Big hall";
        r.tags = { "Drill" };
        list.push_back(r);
    }
    {
        Recipe r;
        r.id = "halfstar.boombap"; r.name = "Boom bap"; r.category = beats; r.genre = "Hip-hop";
        r.description = "90 BPM · swung drums, warm keys and bass";
        r.bpm = 90; r.root = 2; r.scale = ScaleType::Dorian; r.swing = 0.55f; r.kit = hiphop;
        r.drums = { { "Kick", "Kick.wav", { 0, 7, 10 }, 0.92f, 0.85f },
                    { "Snare", "Snare.wav", { 4, 12 }, 0.86f },
                    { "Hi-hat", "Closed Hat.wav", range(0, 16, 2), 0.65f, 0.55f, {}, true },
                    { "Open hat", "Open Hat.wav", { 14 }, 0.6f, 0.5f } };
        r.keys = Keys::Block; r.keysPreset = "Electric piano"; r.keysHits = { 0 }; r.keysLength = 14;
        r.chords = { { 50, 53, 57, 60 }, { 55, 59, 62, 65 }, { 48, 52, 55, 59 }, { 57, 61, 64, 67 } };
        r.roots = { 38, 43, 36, 45 };
        r.bass = Bass::B808; r.bassPreset = "Short 808 (boom bap)";
        r.tags = { "Boom bap" };
        list.push_back(r);
    }
    {
        Recipe r;
        r.id = "halfstar.afro"; r.name = "Afrobeats"; r.category = beats; r.genre = "Afro";
        r.description = "105 BPM · bouncy percussion and bright chords";
        r.bpm = 105; r.root = 0; r.scale = ScaleType::Major; r.swing = 0.2f; r.kit = hiphop;
        r.drums = { { "Kick", "Kick.wav", { 0, 6, 8 }, 0.9f, 0.85f },
                    { "Clap", "Clap.wav", { 12 }, 0.8f },
                    { "Rim", "Rim.wav", { 3, 6, 10, 14 }, 0.7f, 0.6f },
                    { "Hi-hat", "Closed Hat.wav", range(0, 16, 2), 0.6f, 0.5f, {}, true },
                    { "Open hat", "Open Hat.wav", { 10 }, 0.6f, 0.5f } };
        r.keys = Keys::Stabs; r.keysPreset = "Electric piano"; r.keysHits = { 0, 3, 6, 10, 12 }; r.keysLength = 3;
        r.chords = { { 60, 64, 67 }, { 55, 59, 62 }, { 57, 60, 64 }, { 53, 57, 60 } };
        r.roots = { 36, 31, 33, 29 };
        r.bass = Bass::B808; r.bassPreset = "Deep sub";
        r.tags = { "Afro" };
        list.push_back(r);
    }

    // ===== Electronic
    {
        Recipe r;
        r.id = "halfstar.house"; r.name = "House"; r.category = electro; r.genre = "House";
        r.description = "124 BPM · four-on-the-floor, offbeat bass, piano stabs";
        r.bpm = 124; r.root = 5; r.scale = ScaleType::Minor; r.kit = electronic;
        r.drums = { { "Kick", "Kick.wav", { 0, 4, 8, 12 }, 0.95f, 0.85f },
                    { "Clap", "Clap.wav", { 4, 12 }, 0.85f, 0.75f },
                    { "Closed hat", "Closed Hat.wav", range(0, 16, 1), 0.55f, 0.45f, {}, true },
                    { "Open hat", "Open Hat.wav", { 2, 6, 10, 14 }, 0.7f, 0.55f },
                    { "Shaker", "Shaker.wav", range(1, 16, 2), 0.6f, 0.4f } };
        r.keys = Keys::Stabs; r.keysPreset = "Electric piano"; r.keysHits = { 0, 3, 6, 10 }; r.keysLength = 2;
        r.chords = { { 56, 60, 63, 65 }, { 54, 58, 61, 65 }, { 53, 56, 60, 63 }, { 51, 55, 58, 61 } };
        r.roots = { 41, 46, 44, 39 };
        r.bass = Bass::Offbeat; r.bassPreset = "Synth bass";
        r.keysReverb = "Small room";
        r.tags = { "House" };
        list.push_back(r);
    }
    {
        Recipe r;
        r.id = "halfstar.techno"; r.name = "Techno"; r.category = electro; r.genre = "Techno";
        r.description = "130 BPM · driving kick, rolling bass, ride and dark stabs";
        r.bpm = 130; r.root = 9; r.scale = ScaleType::Phrygian; r.kit = electronic;
        r.drums = { { "Kick", "Kick.wav", { 0, 4, 8, 12 }, 0.95f, 0.9f },
                    { "Clap", "Clap.wav", { 4, 12 }, 0.7f, 0.55f },
                    { "Closed hat", "Closed Hat.wav", { 2, 6, 10, 14 }, 0.75f, 0.5f },
                    { "Ride", "Ride.wav", range(0, 16, 2), 0.55f, 0.35f, {}, true },
                    { "Rimshot", "Rimshot.wav", { 3, 11, 14 }, 0.65f, 0.45f } };
        r.keys = Keys::Stabs; r.keysPreset = "Lead"; r.keysHits = { 6 }; r.keysLength = 1;
        r.chords = { { 57, 60, 64 }, { 58, 62, 65 }, { 57, 60, 64 }, { 55, 58, 62 } };
        r.roots = { 33, 34, 33, 31 };
        r.bass = Bass::Rolling; r.bassPreset = "Synth bass";
        r.keysDelay = "Vocal throw";
        r.tags = { "Techno" };
        list.push_back(r);
    }
    {
        Recipe r;
        r.id = "halfstar.edm"; r.name = "EDM"; r.category = electro; r.genre = "EDM";
        r.description = "128 BPM · big supersaw chords, pumping bass and claps";
        r.bpm = 128; r.root = 1; r.scale = ScaleType::Minor; r.kit = electronic;
        r.drums = { { "Kick", "Kick.wav", { 0, 4, 8, 12 }, 0.95f, 0.9f },
                    { "Clap", "Clap.wav", { 4, 12 }, 0.9f, 0.8f },
                    { "Open hat", "Open Hat.wav", { 2, 6, 10, 14 }, 0.75f, 0.55f },
                    { "Crash", "Crash.wav", { 0 }, 0.5f, 0.4f } };
        r.keys = Keys::Block; r.keysPreset = "Supersaw"; r.keysHits = { 0, 3, 6, 10, 12 }; r.keysLength = 2;
        r.chords = { { 61, 64, 68 }, { 57, 61, 64 }, { 64, 68, 71 }, { 59, 63, 66 } };
        r.roots = { 37, 33, 40, 35 };
        r.bass = Bass::Offbeat; r.bassPreset = "Synth bass";
        r.keysReverb = "Big hall";
        r.tags = { "EDM" };
        list.push_back(r);
    }

    // ===== Songs
    {
        Recipe r;
        r.id = "halfstar.pop"; r.name = "Pop"; r.category = songs; r.genre = "Pop";
        r.description = "110 BPM · tight drums, piano chords and a warm bass";
        r.bpm = 110; r.root = 7; r.scale = ScaleType::Major; r.kit = pop;
        r.drums = { { "Kick", "Kick.wav", { 0, 8, 10 }, 0.92f, 0.85f },
                    { "Snare", "Snare.wav", { 4, 12 }, 0.88f, 0.8f },
                    { "Hi-hat", "Closed Hat.wav", range(0, 16, 2), 0.65f, 0.5f, {}, true },
                    { "Tambourine", "Tambourine.wav", { 4, 12 }, 0.6f, 0.45f } };
        r.keys = Keys::Block; r.keysPreset = "Electric piano"; r.keysHits = { 0, 6, 8 }; r.keysLength = 5;
        r.chords = { { 55, 59, 62 }, { 50, 54, 57 }, { 52, 55, 59 }, { 48, 52, 55 } };
        r.roots = { 43, 38, 40, 36 };
        r.bass = Bass::Synth; r.bassPreset = "Synth bass"; r.sidechain = false;
        r.keysReverb = "Small room";
        r.tags = { "Pop" };
        list.push_back(r);
    }
    {
        Recipe r;
        r.id = "halfstar.rnb"; r.name = "R&B"; r.category = songs; r.genre = "R&B";
        r.description = "90 BPM · laid-back groove, snaps, lush seventh chords";
        r.bpm = 90; r.root = 3; r.scale = ScaleType::Major; r.swing = 0.3f; r.kit = pop;
        r.drums = { { "Kick", "Kick.wav", { 0, 7, 10 }, 0.9f, 0.85f },
                    { "Snap", "Snap.wav", { 4, 12 }, 0.85f, 0.7f },
                    { "Hi-hat", "Closed Hat.wav", range(0, 16, 1), 0.5f, 0.4f, { 11 }, true },
                    { "Shaker", "Shaker.wav", { 2, 6, 10, 14 }, 0.5f, 0.35f } };
        r.keys = Keys::Block; r.keysPreset = "Electric piano"; r.keysHits = { 0 }; r.keysLength = 15;
        r.chords = { { 51, 55, 58, 62 }, { 56, 60, 63, 67 }, { 53, 56, 60, 63 }, { 58, 62, 65, 68 } };
        r.roots = { 39, 44, 41, 46 };
        r.bass = Bass::B808; r.bassPreset = "Deep sub"; r.slide = true;
        r.keysReverb = "Vocal plate";
        r.tags = { "R&B" };
        list.push_back(r);
    }

    // ===== Chill
    {
        Recipe r;
        r.id = "halfstar.lofi"; r.name = "Lo-fi"; r.category = chill; r.genre = "Lo-fi";
        r.description = "80 BPM · dusty swung drums, jazzy chords, vinyl crackle";
        r.bpm = 80; r.root = 5; r.scale = ScaleType::Major; r.swing = 0.55f; r.kit = lofi;
        r.drums = { { "Kick", "Kick.wav", { 0, 7, 10 }, 0.9f, 0.85f },
                    { "Snare", "Snare.wav", { 4, 12 }, 0.8f, 0.75f },
                    { "Hi-hat", "Closed Hat.wav", range(0, 16, 2), 0.6f, 0.5f, {}, true },
                    { "Vinyl", "Vinyl Crackle (loop).wav", { 0 }, 0.8f, 0.45f, {}, false, true, 16 } };
        r.keys = Keys::Block; r.keysPreset = "Electric piano"; r.keysHits = { 0 }; r.keysLength = 15;
        r.chords = { { 52, 55, 59, 62 }, { 50, 53, 57, 60 }, { 55, 58, 62, 65 }, { 53, 57, 60, 64 } };
        r.roots = { 40, 38, 43, 41 };
        r.bass = Bass::Synth; r.bassPreset = "Synth bass"; r.sidechain = false;
        r.keysReverb = "Small room";
        r.tags = { "Lo-fi" };
        list.push_back(r);
    }
    {
        Recipe r;
        r.id = "halfstar.ambient"; r.name = "Ambient"; r.category = chill; r.genre = "Ambient";
        r.description = "70 BPM · evolving pads, a drone and soft air";
        r.bpm = 70; r.root = 0; r.scale = ScaleType::Major; r.kit = ambient;
        r.drums = { { "Drone", "Drone (C).wav", { 0 }, 0.7f, 0.5f, {}, false, true, 16 },
                    { "Air", "Air.wav", { 8 }, 0.6f, 0.35f, {}, false, true, 8 } };
        r.keys = Keys::Pad; r.keysPreset = "Soft pad";
        r.chords = { { 60, 64, 67, 71 }, { 57, 60, 64, 67 }, { 53, 57, 60, 64 }, { 55, 59, 62, 67 } };
        r.bass = Bass::None; r.sidechain = false;
        r.keysReverb = "Big hall";
        r.tags = { "Ambient" };
        list.push_back(r);
    }
    return list;
}

class StarterTemplatesModule : public Module {
public:
    void startup() override {
        auto& x = Extensions::get();
        for (const auto& r : recipes())
            x.templates.push_back({ r.id, r.name, r.category, r.genre, r.description, int(r.bpm),
                                    [r](Project& p) { build(p, r); } });
        // "Basic": the sounds and instruments loaded, patterns left empty
        x.templates.push_back({ QStringLiteral("halfstar.basic"), QStringLiteral("Basic"), QStringLiteral("Start"),
                                QString(), QStringLiteral("120 BPM · a drum kit, a synth and empty patterns"), 120,
                                [](Project& p) {
                                    Recipe r;
                                    r.bpm = 120; r.root = 0; r.scale = ScaleType::None;
                                    r.kit = QStringLiteral("HalfstarPopKit");
                                    r.drums = { { "Kick", "Kick.wav", {} }, { "Snare", "Snare.wav", {} },
                                                { "Clap", "Clap.wav", {} }, { "Hi-hat", "Closed Hat.wav", {}, 0.7f, 0.55f },
                                                { "Open hat", "Open Hat.wav", {}, 0.7f, 0.5f } };
                                    r.keys = Keys::None;
                                    r.bass = Bass::None;
                                    build(p, r);
                                    p.addChannel(InstrumentType::Synth, QStringLiteral("Synth"));
                                    p.clips.clear();
                                    ++p.structureVersion;
                                } });
    }
};

HALFSTAR_IMPLEMENT_MODULE(StarterTemplatesModule, "HalfstarStarterTemplates");

} // namespace

} // namespace halfstar

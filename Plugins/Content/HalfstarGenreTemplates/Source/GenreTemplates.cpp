// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Genre Templates — starter projects built from the other plugins: a groove, a chord
// progression, a bassline and a melody, played by genre presets, laid out in song sections.
#include "Songwriter.h"
#include "core/Arranging.h"
#include "core/Extensions.h"
#include "core/Presets.h"

namespace halfstar {

namespace {

struct Voice { QString kind, preset; float volume = 0.6f; int octave = 0; };
struct Fx { QString track, effect, preset; };      // track: "Keys", "Bass", "Lead", "Drums" (every drum), "Master"

struct Recipe {
    QString id, name, category, description;
    int bpm = 120;
    int root = 9;
    ScaleType scale = ScaleType::Minor;
    QString grooveStyle, groove;
    int progression = 0;                           // index within its style
    QString progressionStyle;
    songwriter::BassStyle bassStyle = songwriter::BassStyle::Trap;
    songwriter::MelodyStyle melody = songwriter::MelodyStyle::Hook;
    unsigned seed = 1;
    Voice keys, bass, lead;
    std::vector<Fx> effects;
    QString mainSection = QStringLiteral("Drop");
    float drumLevel = 1.f;                         // leaves room for the loudest kits
};

constexpr int kIntro = 4 * TICKS_PER_BAR, kMain = 8 * TICKS_PER_BAR;

void build(Project& p, const Recipe& r) {
    p.clear();
    p.title = QStringLiteral("New project");
    p.bpm = r.bpm;
    p.scaleRoot = r.root;
    p.scale = r.scale;
    p.tags = QStringList { r.name };

    std::vector<int> drums, intro; // intro: tracks that also play the first bars
    for (const auto& g : Extensions::get().grooves) {
        if (g.style != r.grooveStyle || g.name != r.groove) continue;
        for (const auto& row : g.rows) {
            // pitched rows would fight with the bassline and the melody
            if (row.role == QStringLiteral("bass") || row.track == QStringLiteral("Cowbell")) continue;
            Track& t = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, row.track);
            t.samplePath = arranging::groovePath(row);
            t.volume = row.volume * r.drumLevel;
            t.params[SamplerP::CutItself] = row.cutItself ? 1.f : 0.f;
            const int id = t.id;
            Clip& c = p.addNoteClip(id, kIntro, kMain, 2 * TICKS_PER_BAR);
            arranging::writeSteps(*p.pattern(c.patternId), row.steps, g.swing);
            drums.push_back(id);
            if (row.role == QStringLiteral("hat") || row.role == QStringLiteral("shaker")) intro.push_back(id);
        }
        break;
    }

    // Harmony, then what follows it
    std::vector<Note> chords;
    int index = 0;
    for (const auto& pr : songwriter::progressions())
        if (r.progressionStyle == QString::fromUtf8(pr.style) && index++ == r.progression) chords = songwriter::writeProgression(pr, r.root, r.scale);
    const auto spans = songwriter::findChords(chords, 4 * TICKS_PER_BAR);
    const songwriter::Key key(r.root, r.scale, true);

    auto addVoice = [&](const QString& name, const Voice& v, std::vector<Note> notes) {
        const InstrumentType type = instrumentForFeature(QStringLiteral("instrument:") + v.kind);
        Track& t = p.addTrack(TrackKind::Instrument, type, name);
        presets::applyNamed(v.kind, v.preset, t.params);
        t.volume = v.volume;
        const int id = t.id;
        for (Note& n : notes) n.key = std::clamp(n.key + 12 * v.octave, 0, 127);
        Clip& c = p.addNoteClip(id, kIntro, kMain, 4 * TICKS_PER_BAR);
        p.pattern(c.patternId)->notes = std::move(notes);
        return id;
    };
    const int keys = addVoice(QStringLiteral("Keys"), r.keys, chords);
    const int bass = addVoice(QStringLiteral("Bass"), r.bass, songwriter::writeBass(r.bassStyle, spans, key, r.seed));
    const int lead = addVoice(QStringLiteral("Lead"), r.lead, songwriter::writeMelody(r.melody, spans, key, 4 * TICKS_PER_BAR, r.seed));
    intro.push_back(keys);

    // The intro plays linked copies: a change in the main part is heard there too
    for (const int id : intro) {
        int clip = 0;
        for (const auto& c : p.clips) if (c.track == id) { clip = c.id; break; }
        if (clip) p.duplicateClip(clip, 0, true).length = kIntro;
    }

    for (const auto& f : r.effects) {
        const EffectType type = effectForFeature(QStringLiteral("effect:") + f.effect);
        EffectSlot fx;
        fx.type = type;
        fx.params = defaultValues(effectParams(type));
        if (fx.params.empty()) continue; // that plugin is turned off
        if (!f.preset.isEmpty()) presets::applyNamed(effectName(type), f.preset, fx.params);
        std::vector<int> on;
        if (f.track == QStringLiteral("Keys")) on = { keys };
        else if (f.track == QStringLiteral("Bass")) on = { bass };
        else if (f.track == QStringLiteral("Lead")) on = { lead };
        else if (f.track == QStringLiteral("Drums")) on = drums;
        else on = { MASTER_ID };
        for (const int id : on) {
            fx.uid = p.newId();
            auto& chain = p.track(id)->effects;
            // on the master, before the limiter that protects the output
            chain.insert(id == MASTER_ID && !chain.empty() ? chain.end() - 1 : chain.end(), fx);
        }
    }
    p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Vocals"));

    p.markers = { { 0, QStringLiteral("Intro") }, { kIntro, r.mainSection } };
    p.loopStart = kIntro;
    p.loopEnd = kIntro + 4 * TICKS_PER_BAR;
    p.looping = true;
    ++p.structureVersion;
}

std::vector<Recipe> recipes() {
    using songwriter::BassStyle;
    using songwriter::MelodyStyle;
    const QString beats = QStringLiteral("Beats"), electro = QStringLiteral("Electronic"), songs = QStringLiteral("Songs");
    std::vector<Recipe> l;
    auto add = [&l](Recipe r) { l.push_back(std::move(r)); };
    add({ "halfstar.phonk", "Phonk", beats, "150 BPM · cowbell melody, distorted bass and crushed drums", 150, 6, ScaleType::Minor, "Phonk", "Drift", 0, "Phonk",
          BassStyle::Trap, MelodyStyle::Cowbell, 4, { "Acoustic", "Haunted piano", 0.42f }, { "FM", "Drift bass", 0.6f }, { "Synth", "Phonk cowbell", 0.52f },
          { { "Master", "Tape", "Boom bap tape" } }, "Drop", 0.66f });
    add({ "halfstar.rage", "Rage", beats, "155 BPM · wide synth lead over heavy 808s", 155, 1, ScaleType::Minor, "Trap", "Rage", 0, "EDM",
          BassStyle::Trap, MelodyStyle::Hook, 3, { "Synth", "Hyper lead", 0.4f }, { "808", "Distorted 808", 0.82f }, { "Macro", "Dark bell", 0.5f },
          { { "Keys", "Stereo", "Wide synths" }, { "Lead", "Space", "Drill atmosphere" } } });
    add({ "halfstar.jersey", "Jersey club", beats, "140 BPM · bouncing kicks, chopped plucks and pitched harp", 140, 10, ScaleType::Minor, "Jersey club", "Club bounce", 1, "EDM",
          BassStyle::House, MelodyStyle::Hook, 2, { "Synth", "Club pluck", 0.55f }, { "FM", "Garage bass", 0.56f }, { "Acoustic", "Pitched harp", 0.6f },
          { { "Keys", "Pump", "Club bounce" }, { "Lead", "Delay", "Slapback" } }, "Drop", 0.74f });
    add({ "halfstar.amapiano", "Amapiano", beats, "112 BPM · log drums, soft keys and rolling shakers", 112, 0, ScaleType::Minor, "Amapiano", "Log drum", 0, "Amapiano",
          BassStyle::LogDrum, MelodyStyle::Guitar, 5, { "FM", "Amapiano keys", 0.55f }, { "FM", "Log drum", 0.56f }, { "Acoustic", "Afro marimba", 0.45f },
          { { "Keys", "Space", "Drill atmosphere" }, { "Lead", "Delay", "Vocal throw" } }, "Groove", 0.85f });
    add({ "halfstar.reggaeton", "Reggaeton", songs, "95 BPM · dembow, plucked chords and a deep bass", 95, 9, ScaleType::Minor, "Reggaeton", "Dembow", 0, "Reggaeton",
          BassStyle::Reggaeton, MelodyStyle::Guitar, 2, { "Synth", "Perreo pluck", 0.58f }, { "FM", "Dembow bass", 0.68f }, { "Acoustic", "Latin guitar", 0.6f },
          { { "Lead", "Reverb", "Small room" } }, "Chorus" });
    add({ "halfstar.synthwave", "Synthwave", songs, "105 BPM · gated snare, driving bass and neon leads", 105, 4, ScaleType::Minor, "Synthwave", "Outrun", 0, "Synthwave",
          BassStyle::Synthwave, MelodyStyle::Lead, 3, { "Macro", "Analog strings", 0.62f }, { "Synth", "Outrun bass", 0.78f }, { "Synth", "Neon lead", 0.55f },
          { { "Keys", "Tape", "VHS" }, { "Lead", "Delay", "Vocal throw" }, { "Lead", "Reverb", "Big hall" } }, "Chorus" });
    add({ "halfstar.garage", "UK garage", electro, "132 BPM · shuffled 2-step, organ bass and deep chords", 132, 5, ScaleType::Minor, "UK garage", "2-step", 2, "House",
          BassStyle::House, MelodyStyle::Hook, 6, { "Synth", "Deep chord", 0.68f }, { "FM", "Organ bass", 0.68f }, { "Macro", "Vocal keys", 0.45f },
          { { "Keys", "Space", "Drill atmosphere" }, { "Lead", "Delay", "Slapback" } } });
    add({ "halfstar.hardtechno", "Hard techno", electro, "150 BPM · distorted kick, acid line and warehouse space", 150, 9, ScaleType::Phrygian, "Techno", "Hard", 1, "Techno",
          BassStyle::Techno, MelodyStyle::Bells, 7, { "Synth", "Dub chord", 0.5f }, { "FM", "Rumble sub", 0.4f }, { "Synth", "Acid", 0.5f, -2 },
          { { "Keys", "Space", "Warehouse" }, { "Bass", "Pump", "Techno rumble" }, { "Keys", "Pump", "House pump" } }, "Drop", 0.62f });
    add({ "halfstar.dnb", "Drum & bass", electro, "174 BPM · fast breaks, reese bass and liquid pads", 174, 7, ScaleType::Minor, "Drum & bass", "Roller", 0, "Drum & bass",
          BassStyle::DrumAndBass, MelodyStyle::Hook, 1, { "Macro", "Liquid pad", 0.66f }, { "Synth", "Reese", 0.66f }, { "FM", "Digital bells", 0.42f },
          { { "Keys", "Pump", "House pump" }, { "Lead", "Reverb", "Big hall" } } });
    add({ "halfstar.dubstep", "Dubstep", electro, "140 BPM · half-time drums and a wobbling bass", 140, 4, ScaleType::Minor, "Dubstep", "Half-time", 1, "EDM",
          BassStyle::Trap, MelodyStyle::Bells, 2, { "Macro", "Cold choir", 0.6f }, { "FM", "Wobble 1/4", 0.8f }, { "Synth", "Festival lead", 0.36f },
          { { "Bass", "Multiband", "Drop loudness" }, { "Lead", "Reverb", "Big hall" } } });
    return l;
}

class GenreTemplatesModule : public Module {
public:
    void startup() override {
        for (const auto& r : recipes())
            Extensions::get().templates.push_back({ r.id, r.name, r.category, r.grooveStyle, r.description, r.bpm, [r](Project& p) { build(p, r); } });
    }
};

HALFSTAR_IMPLEMENT_MODULE(GenreTemplatesModule, "HalfstarGenreTemplates");

} // namespace

} // namespace halfstar

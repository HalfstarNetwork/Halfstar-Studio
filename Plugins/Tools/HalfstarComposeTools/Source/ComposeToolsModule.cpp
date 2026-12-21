// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Compose Tools — chords, arpeggiator, humanize, quantize, legato and
// rhythm generators for the piano roll and the sequencer.
#include "MusicTools.h"
#include "core/Extensions.h"

namespace halfstar {

class ComposeToolsModule : public Module {
public:
    void startup() override {
        auto& x = Extensions::get();
        for (int c = 1; c < int(music::Chord::Count); ++c) {
            const auto chord = music::Chord(c);
            x.chordShapes.push_back({ music::chordName(chord), [chord](int root, int scaleRoot, ScaleType scale) {
                                          return music::chordKeys(root, chord, scaleRoot, scale);
                                      } });
        }
        const std::pair<QString, int> rates[] = { { QStringLiteral("1/8"), PPQ / 2 }, { QStringLiteral("1/16"), PPQ / 4 },
                                                  { QStringLiteral("1/16 triplet"), PPQ / 6 }, { QStringLiteral("1/32"), PPQ / 8 } };
        for (int m = 0; m < int(music::ArpMode::Count); ++m)
            for (const auto& [name, rate] : rates) {
                const auto mode = music::ArpMode(m);
                const int r = rate;
                x.noteTools.push_back({ QStringLiteral("Arpeggiate/%1/%2").arg(music::arpModeName(mode), name),
                                        QStringLiteral("Arpeggiate"), false,
                                        [mode, r](std::vector<Note>& n, const NoteToolContext&) { n = music::arpeggiate(n, mode, r); } });
            }
        x.noteTools.push_back({ QStringLiteral("Humanize"), QStringLiteral("Humanize"), false,
                                [](std::vector<Note>& n, const NoteToolContext& c) { music::humanize(n, 0.6f, 4, c.seed); } });
        x.noteTools.push_back({ QStringLiteral("Humanize velocities"), QStringLiteral("Humanize"), true,
                                [](std::vector<Note>& n, const NoteToolContext& c) { music::humanize(n, 0.7f, 0, c.seed); } });
        x.noteTools.push_back({ QStringLiteral("Quantize to grid"), QStringLiteral("Quantize"), false,
                                [](std::vector<Note>& n, const NoteToolContext& c) { music::quantize(n, c.gridTicks, 1.f, c.lengthTicks); } });
        x.noteTools.push_back({ QStringLiteral("Legato (fill gaps)"), QStringLiteral("Legato"), false,
                                [](std::vector<Note>& n, const NoteToolContext&) { music::legato(n); } });

        for (int s = 0; s < int(music::HatStyle::Count); ++s) {
            const auto style = music::HatStyle(s);
            x.generators.push_back({ QStringLiteral("Hi-hats/") + music::hatStyleName(style),
                                     [style](int len, unsigned seed) { return music::generateHats(style, len, seed); } });
        }
        for (int s = 0; s < int(music::KickStyle::Count); ++s) {
            const auto style = music::KickStyle(s);
            x.generators.push_back({ QStringLiteral("Kicks and bass rhythm/") + music::kickStyleName(style),
                                     [style](int len, unsigned seed) { return music::generateKicks(style, len, seed); } });
        }
    }
};

HALFSTAR_IMPLEMENT_MODULE(ComposeToolsModule, "HalfstarComposeTools");

} // namespace halfstar

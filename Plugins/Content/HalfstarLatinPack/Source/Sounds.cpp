// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Reggaeton & Latin Pack: every sound is synthesized here at build time.
#include "halfstar/soundgen/Genres.h"

namespace halfstar::soundgen {

std::vector<Sound> sounds() {
    const auto kick1 = [] { return clip(kick({ 52, 150, 34, 8.5f, 0.4f, 1.9f, 0.4 }), 1.4f); };
    const auto dembow = [] { return clip(snare2({ 260, 90, 0.8f, 28, 0.9f, 22, 5400, 0.7f, 0.25 }), 1.5f); };
    const auto rimshot = [] { return rim(1950.f, 640.f); };
    const auto closed = [] { return hat(0.07, 80.f, 8500.f, 0.12f); };
    const auto timbale = [] { return metal(520, 14, 0.5f, 0.5); };
    const auto conga = [] { return hand(230, 12, 0.4f); };
    return {
        { "Kicks/Kick Perreo.wav", kick1 },
        { "Kicks/Kick Soft.wav", [] { return kick({ 50, 90, 25, 8.f, 0.2f, 1.2f, 0.4 }); } },
        { "Snares/Dembow Snare.wav", dembow },
        { "Snares/Dembow Snare Bright.wav", [] { return clip(snare2({ 300, 60, 0.5f, 32, 1.1f, 24, 7000, 0.8f, 0.22 }), 1.4f); } },
        { "Snares/Rimshot.wav", rimshot },
        { "Snares/Clap.wav", [] { return clap(1450.f, 18.f, 0.35); } },
        { "Hats/Closed Hat.wav", closed },
        { "Hats/Guiro.wav", [] { Buf b(0.4); Rng r; Biquad bp; bp.set(Biquad::BandPass, SR, 3800, 1.6f); for (int i = 0; i < b.n(); ++i) { const float t = b.t(i), g = std::fmod(t * (55.f + 40.f * t), 1.f); b.set(i, bp.process(r.next()) * std::exp(-g * 7.f) * std::min(1.f, t * 12.f)); } b.normalize(0.7f); return b; } },
        { "Percussion/Timbale High.wav", [] { return metal(760, 16, 0.5f, 0.45); } },
        { "Percussion/Timbale Low.wav", timbale },
        { "Percussion/Conga Open.wav", conga },
        { "Percussion/Conga Slap.wav", [] { return hand(330, 26, 1.1f, 0.1f, 0.2); } },
        { "Percussion/Cowbell.wav", [] { return cowbell(590, 890, 16.f, 0.35); } },
        { "Percussion/Clave.wav", [] { return metal(2450, 30, 0.15f, 0.2); } },
        { "Bass/Reggaeton Sub (C).wav", [] { return bass808(1.6f, 2.2f); } },
        { "Loops/Dembow Loop 95 BPM.wav", [=] { return loop(95, { { kick1(), "X...X...X...X..." }, { dembow(), "...X..X....X..X.", 0.75f }, { closed(), "x.x.x.x.x.x.x.x.", 0.28f } }); } },
        { "Loops/Perreo Loop 98 BPM.wav", [=] { return loop(98, { { kick1(), "X...X...X...X..." }, { dembow(), "...X..X....X..X." "...X..X....X..XX", 0.7f }, { rimshot(), "......x.......x.", 0.4f, 0.3f }, { timbale(), "................" "............x.xx", 0.35f, -0.3f }, { closed(), "xoxoxoxoxoxoxoxo", 0.25f } }); } },
        { "Loops/Latin Percussion Loop 100 BPM.wav", [=] { return loop(100, { { conga(), "..x...xx..x...xx", 0.7f, -0.3f }, { hand(330, 26, 1.1f, 0.1f, 0.2), "x.....o.x.....o.", 0.5f, -0.2f }, { metal(2450, 30, 0.15f, 0.2), "x..x..x...x.x...", 0.4f, 0.4f }, { closed(), "xoxoxoxoxoxoxoxo", 0.25f } }); } },
    };
}

} // namespace halfstar::soundgen

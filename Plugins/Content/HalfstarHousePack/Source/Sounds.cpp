// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// House Pack: every sound is synthesized here at build time.
#include "halfstar/soundgen/Genres.h"

namespace halfstar::soundgen {

std::vector<Sound> sounds() {
    const auto kick1 = [] { return clip(kick({ 49, 170, 40, 7.5f, 0.35f, 1.8f, 0.45 }), 1.3f); };
    const auto clap1 = [] { return room(clap(1150.f, 13.f, 0.45), 0.7f, 0.3f); };
    const auto closed = [] { return hat(0.06, 90.f, 9000.f, 0.2f); };
    const auto open = [] { return hat(0.28, 14.f, 8200.f, 0.22f); };
    const auto shake = [] { return shaker(0.1, 7800.f); };
    const auto perc = [] { return hand(330, 20, 0.5f, 0.12f, 0.25); };
    return {
        { "Kicks/Kick House.wav", kick1 },
        { "Kicks/Kick Deep.wav", [] { return kick({ 46, 110, 28, 6.f, 0.15f, 1.3f, 0.5 }); } },
        { "Kicks/Kick Tech.wav", [] { return clip(kick({ 53, 240, 55, 10.f, 0.6f, 2.f, 0.35 }), 1.6f); } },
        { "Claps/Clap Classic.wav", clap1 },
        { "Claps/Clap Dry.wav", [] { return clap(1350.f, 24.f, 0.3); } },
        { "Claps/Snare 909.wav", [] { return snare2({ 185, 130, 0.7f, 26, 1.f, 14, 5400, 0.4f, 0.35 }); } },
        { "Hats/Closed Hat.wav", closed },
        { "Hats/Open Hat.wav", open },
        { "Hats/Ride.wav", ride },
        { "Hats/Shaker.wav", shake },
        { "Percussion/Tom Perc.wav", perc },
        { "Percussion/Woodblock.wav", [] { return metal(920, 34, 0.35f, 0.2); } },
        { "Stabs/Organ Stab (Cm7).wav", [] { return organ({ 48, 60, 63, 67, 70 }); } },
        { "Stabs/Deep Chord (Cm9).wav", [] { return room(stab({ 48, 60, 63, 67, 70, 74 }, 1600, 5.f, 0.9, 3), 1.2f, 0.45f); } },
        { "Stabs/Saw Stab (Cm).wav", [] { return room(stab({ 60, 63, 67, 72 }, 5000, 8.f, 0.5), 0.8f, 0.3f); } },
        { "Bass/Organ Bass (C).wav", [] { return organ({ 36 }, 5.f, 0.5); } },
        { "Vocals/Chop Ah (C).wav", [] { return room(vox(60, kAh, 0.4, 1.f), 1.0f, 0.4f); } },
        { "Loops/House Loop 124 BPM.wav", [=] { return loop(124, { { kick1(), "X...X...X...X..." }, { clap1(), "....X.......X...", 0.6f }, { open(), "..x...x...x...x.", 0.4f }, { closed(), "xoxoxoxoxoxoxoxo", 0.25f }, { shake(), "xoXoxoXoxoXoxoXo", 0.25f, 0.3f } }, 0.12f); } },
        { "Loops/Tech House Loop 128 BPM.wav", [=] { return loop(128, { { kick1(), "X...X...X...X..." }, { clap1(), "....X.......X..o", 0.55f }, { closed(), "..x...x...x...x.", 0.45f }, { perc(), "x..x..x...x..x.o" "x..x..x...xx.x..", 0.45f, 0.25f }, { shake(), "xoxoxoxoxoxoxoxo", 0.28f, -0.3f } }, 0.08f); } },
        { "Loops/Garage Loop 132 BPM.wav", [=] { return loop(132, { { kick1(), "X.........X....." "X..x......X....." }, { clap1(), "....X.......X...", 0.65f }, { closed(), "x.xox.xxx.xox.xo", 0.35f }, { perc(), "..o....x..o....." , 0.4f, 0.4f } }, 0.4f); } },
    };
}

} // namespace halfstar::soundgen

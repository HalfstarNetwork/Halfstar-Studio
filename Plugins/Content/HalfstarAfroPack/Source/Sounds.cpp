// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Afro & Amapiano Pack: every sound is synthesized here at build time.
#include "halfstar/soundgen/Genres.h"

namespace halfstar::soundgen {

std::vector<Sound> sounds() {
    const auto kick1 = [] { return kick({ 50, 120, 34, 9.f, 0.3f, 1.4f, 0.4 }); };
    const auto shake = [] { return shaker(0.12, 7200.f); };
    const auto rimshot = [] { return rim(1750.f, 560.f); };
    const auto log = [](float k) { return logDrum(k); };
    const auto conga = [] { return hand(210, 11, 0.35f); };
    const auto bongo = [] { return hand(390, 18, 0.5f, 0.15f, 0.3); };
    return {
        { "Kicks/Kick Afro.wav", kick1 },
        { "Kicks/Kick Soft.wav", [] { return kick({ 46, 80, 25, 7.f, 0.12f, 1.1f, 0.5 }); } },
        { "Snares/Rim Afro.wav", rimshot },
        { "Snares/Snare Afro.wav", [] { return room(snare2({ 230, 60, 0.6f, 26, 0.7f, 22, 6000, 0.4f, 0.25 }), 0.6f, 0.35f); } },
        { "Snares/Clap Wide.wav", [] { return room(clap(1200.f, 14.f, 0.45), 0.8f, 0.4f); } },
        { "Log Drums/Log Drum (C).wav", [] { return logDrum(36); } },
        { "Log Drums/Log Drum Hard (C).wav", [] { return clip(logDrum(36, 5.5f, 5.f), 1.6f); } },
        { "Log Drums/Log Drum Long (C).wav", [] { return logDrum(36, 2.2f, 2.2f, 1.8); } },
        { "Hats/Shaker.wav", shake },
        { "Hats/Shaker Long.wav", [] { return shaker(0.25, 5500.f); } },
        { "Hats/Closed Hat.wav", [] { return hat(0.07, 80.f, 9000.f, 0.08f); } },
        { "Hats/Open Hat.wav", [] { return hat(0.35, 12.f, 8500.f, 0.08f); } },
        { "Percussion/Conga Low.wav", conga },
        { "Percussion/Conga High.wav", [] { return hand(300, 15, 0.45f); } },
        { "Percussion/Bongo.wav", bongo },
        { "Percussion/Talking Drum.wav", [] { return hand(170, 7, 0.25f, 0.9f, 0.6); } },
        { "Percussion/Woodblock.wav", [] { return metal(1100, 38, 0.3f, 0.2); } },
        { "Percussion/Agogo.wav", [] { return metal(1480, 11, 0.55f, 0.5); } },
        { "Keys/Amapiano Chord (Cm9).wav", [] { return room(organ({ 60, 63, 67, 70, 74 }, 2.2f, 1.6), 1.4f, 0.35f); } },
        { "Loops/Amapiano Loop 112 BPM.wav", [=] { return loop(112, { { kick1(), "X...X...X...X..." }, { shake(), "xoXoxoXoxoXoxoXo", 0.4f, 0.2f }, { log(36), "...X..X....X..X." "...X..X.X..X...." , 0.8f }, { log(31), "..............X." "..........X...X.", 0.8f }, { rimshot(), "...x..x...x....." , 0.35f, -0.3f }, { bongo(), "..o....o.o....oo", 0.3f, 0.5f } }, 0.1f); } },
        { "Loops/Afrobeats Loop 104 BPM.wav", [=] { return loop(104, { { kick1(), "X.....X.X......." }, { rimshot(), "...X..X....X..X.", 0.6f }, { shake(), "XoxoXoxoXoxoXoxo", 0.4f, 0.25f }, { conga(), "..o..x....o..x.x", 0.4f, -0.4f } }, 0.12f); } },
        { "Loops/Percussion Loop 120 BPM.wav", [=] { return loop(120, { { conga(), "x..o..x...x..o..", 0.6f, -0.35f }, { bongo(), "..x..o..x.o..xoo", 0.5f, 0.35f }, { shake(), "XoxoXoxoXoxoXoxo", 0.45f } }, 0.1f); } },
    };
}

} // namespace halfstar::soundgen

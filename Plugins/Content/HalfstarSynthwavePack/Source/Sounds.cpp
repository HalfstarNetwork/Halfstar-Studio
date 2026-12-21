// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Synthwave Pack: every sound is synthesized here at build time.
#include "halfstar/soundgen/Genres.h"

namespace halfstar::soundgen {

std::vector<Sound> sounds() {
    const auto kick1 = [] { return kick({ 54, 140, 36, 9.f, 0.45f, 1.6f, 0.4 }); };
    const auto gated = [] { return cut(room(snare2({ 180, 70, 1.2f, 14, 1.f, 9, 4800, 0.6f, 0.4 }), 2.2f, 1.1f, 0.25f, 0.2), 0.42, 0.04); };
    const auto closed = [] { return hat(0.08, 65.f, 8000.f, 0.3f); };
    const auto open = [] { return hat(0.35, 11.f, 7600.f, 0.3f); };
    const auto tom = [](float hz) { return room(tonal(hz * 1.7f, hz, 20, 7, 0.6), 1.2f, 0.4f); };
    return {
        { "Kicks/Kick 80s.wav", kick1 },
        { "Snares/Snare Gated.wav", gated },
        { "Snares/Clap 80s.wav", [] { return room(clap(1000.f, 11.f, 0.5), 0.9f, 0.4f); } },
        { "Hats/Closed Hat.wav", closed },
        { "Hats/Open Hat.wav", open },
        { "Toms/Tom High.wav", [=] { return tom(190); } },
        { "Toms/Tom Mid.wav", [=] { return tom(140); } },
        { "Toms/Tom Low.wav", [=] { return tom(95); } },
        { "Synths/Brass Stab (C).wav", [] { return room(stab({ 48, 60, 64, 67 }, 4200, 2.4f, 1.2, 5, 0.1f), 1.4f, 0.35f); } },
        { "Synths/Orchestra Hit (Cm).wav", [] { return crush(room(drive(stab({ 36, 48, 55, 60, 63, 67, 72 }, 5000, 4.f, 0.8, 7), 1.5f), 1.2f, 0.5f), 2, 9.f); } },
        { "Bass/Synth Bass (C).wav", [] { return drive(stab({ 36 }, 1400, 5.f, 0.6, 2, 0.45f), 1.5f); } },
        { "FX/Laser Tom.wav", [] { return room(tonal(1400, 70, 12, 5, 0.8), 1.4f, 0.4f); } },
        { "Loops/Synthwave Loop 100 BPM.wav", [=] { return loop(100, { { kick1(), "X...X...X...X..." "X...X...X..xX..." }, { gated(), "....X.......X...", 0.8f }, { closed(), "x.x.x.x.x.x.x.x.", 0.32f }, { open(), "................" "..............x.", 0.3f } }); } },
        { "Loops/Outrun Loop 118 BPM.wav", [=] { return loop(118, { { kick1(), "X...X...X...X..." }, { gated(), "....X.......X...", 0.75f }, { closed(), "xoxoxoxoxoxoxoxo", 0.3f }, { tom(140), "................" "..........x.x...", 0.5f, -0.3f }, { tom(95), "................" "..............x.", 0.5f, 0.3f } }); } },
    };
}

} // namespace halfstar::soundgen

// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Drill Pack: every sound is synthesized here at build time.
#include "halfstar/soundgen/Genres.h"

namespace halfstar::soundgen {

std::vector<Sound> sounds() {
    const auto kick1 = [] { return clip(kick({ 47, 210, 34, 7.5f, 0.7f, 2.4f, 0.45 }), 1.6f); };
    const auto kick2 = [] { return clip(kick({ 52, 260, 45, 10.f, 0.9f, 2.f, 0.3 }), 1.8f); };
    const auto snare1 = [] { return clip(snare2({ 205, 120, 0.8f, 24, 0.9f, 20, 5600, 0.8f, 0.3 }), 1.4f); };
    const auto snare3 = [] { return room(snare2({ 250, 80, 0.5f, 30, 1.f, 16, 6500, 0.7f, 0.3 }), 0.7f, 0.5f); };
    const auto rimshot = [] { return drive(rim(1850.f, 610.f), 1.6f); };
    const auto closed = [] { return hat(0.07, 85.f, 8500.f, 0.12f); };
    const auto open = [] { return hat(0.32, 13.f, 8000.f, 0.14f); };
    const auto perc = [] { return metal(880, 26, 0.6f, 0.25); };
    return {
        { "Kicks/Kick Punch.wav", kick1 },
        { "Kicks/Kick Short.wav", kick2 },
        { "Snares/Snare Dry.wav", snare1 },
        { "Snares/Snare Room.wav", snare3 },
        { "Snares/Rimshot.wav", rimshot },
        { "Snares/Clap Tight.wav", [] { return clip(clap(1500.f, 30.f, 0.25), 1.5f); } },
        { "Hats/Closed Hat.wav", closed },
        { "Hats/Closed Hat Dark.wav", [] { return eq(hat(0.08, 70.f, 6000.f, 0.2f), Biquad::LowPass, 11000); } },
        { "Hats/Open Hat.wav", open },
        { "Percussion/Perc Metal.wav", perc },
        { "Percussion/Perc Wood.wav", [] { return hand(620, 40, 0.8f, 0.1f, 0.2); } },
        { "Percussion/Vox Oh.wav", [] { return room(vox(52, kOh, 0.35, 3.f), 1.0f, 0.4f); } },
        { "Bass/808 Slide (C).wav", [] { return bass808(3.2f, 1.1f); } },
        { "Bass/808 Dirty (C).wav", [] { return clip(bass808(6.f, 1.3f), 1.5f); } },
        { "FX/Reverse Crash.wav", [] { return reversed(crash(2.4f, 1.8)); } },
        { "FX/Siren.wav", [] { Buf b(3.0); double ph = 0; for (int i = 0; i < b.n(); ++i) { const float t = b.t(i); ph += (620.f + 260.f * std::sin(t * 2.6f)) / SR; b.set(i, std::tanh(std::sin(float(ph) * TWO_PI) * 2.f) * std::min(1.f, t * 2.f)); } b.fadeOut(1.2); return room(level(eq(std::move(b), Biquad::LowPass, 3000), 0.6f), 1.8f, 0.6f, 0.4f, 1.0); } },
        { "Loops/Drill Drum Loop 142 BPM.wav", [=] { return loop(142, { { kick1(), "X......x..X....." "X.....x...x..X.." }, { snare1(), "......X.......X." "......X......X.." }, { closed(), "x..x..x.x..x..x." "x..x..x.x..x.xoo" , 0.4f }, { open(), "................" "..........x.....", 0.35f }, { perc(), "...o......o....." "...o.......o.o..", 0.4f, 0.4f } }); } },
        { "Loops/Drill Hat Loop 142 BPM.wav", [=] { return loop(142, { { closed(), "X..x..X.X..x..Xo" "X..x..X.X.oxooXo", 0.8f }, { rimshot(), "......x........." "......x......o..", 0.4f, 0.3f } }); } },
    };
}

} // namespace halfstar::soundgen

// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Phonk Pack: every sound is synthesized here at build time.
#include "halfstar/soundgen/Genres.h"

namespace halfstar::soundgen {

std::vector<Sound> sounds() {
    const auto kick1 = [] { return clip(kick({ 48, 230, 30, 6.f, 0.8f, 4.f, 0.5 }), 3.f); };
    const auto snare1 = [] { return clip(crush(snare2({ 190, 110, 1.f, 18, 1.1f, 13, 4800, 0.7f, 0.4 }), 2, 9.f), 2.f); };
    const auto clap1 = [] { return clip(crush(clap(1250.f, 16.f, 0.4), 2, 10.f), 2.f); };
    const auto closed = [] { return crush(hat(0.09, 60.f, 7000.f, 0.25f), 2, 9.f); };
    const auto open = [] { return crush(hat(0.4, 9.f, 6500.f, 0.25f), 2, 9.f); };
    const auto bell = [] { return drive(cowbell(), 2.2f, 0.85f); };
    return {
        { "Kicks/Kick Drift.wav", kick1 },
        { "Kicks/Kick Memphis.wav", [] { return crush(kick({ 52, 130, 26, 8.f, 0.3f, 1.8f, 0.4 }), 3, 8.f); } },
        { "Snares/Snare Crushed.wav", snare1 },
        { "Snares/Clap Crushed.wav", clap1 },
        { "Snares/Snare Tape.wav", [] { return lofi(snare2({ 175, 90, 0.9f, 20, 1.f, 12, 4200, 0.5f, 0.4 }), 5200.f); } },
        { "Hats/Closed Hat.wav", closed },
        { "Hats/Open Hat.wav", open },
        { "Cowbells/Cowbell (C5).wav", [] { return cowbell(523.25f, 776.f); } },
        { "Cowbells/Cowbell Drive (C5).wav", [] { return clip(cowbell(523.25f, 776.f, 6.f, 0.8), 2.4f); } },
        { "Cowbells/Cowbell Long (C5).wav", [] { return room(cowbell(523.25f, 776.f, 3.f, 1.2), 1.2f, 0.5f); } },
        { "Cowbells/Cowbell Tape (C5).wav", [] { return lofi(cowbell(523.25f, 776.f, 7.f, 0.7), 3800.f); } },
        { "Bass/808 Overdrive (C).wav", [] { return clip(bass808(8.f, 1.0f), 2.2f); } },
        { "Bass/808 Fuzz (C).wav", [] { return crush(clip(bass808(10.f, 1.5f), 3.f), 3, 7.f); } },
        { "Vocals/Chop Hey.wav", [] { return crush(vox(50, kEh, 0.3, 5.f), 3, 8.f); } },
        { "Vocals/Chop Oh.wav", [] { return crush(vox(45, kOh, 0.45, 2.f), 3, 8.f); } },
        { "FX/Vinyl Stop.wav", [] { Buf b(1.0); double ph = 0; Rng r; for (int i = 0; i < b.n(); ++i) { const float t = b.t(i), k = (1.f - t) * (1.f - t); ph += 320.f * k / SR; b.set(i, (std::tanh(std::sin(float(ph) * TWO_PI) * 3.f) + r.next() * 0.2f) * k); } b.normalize(0.7f); return b; } },
        { "Loops/Drift Drum Loop 150 BPM.wav", [=] { return loop(150, { { kick1(), "X..X..X...X..X.." "X..X..X...X.X..." }, { clap1(), "....X.......X...", 0.75f }, { closed(), "x.x.x.x.x.x.x.xx", 0.35f }, { open(), "..x...x...x...x.", 0.25f } }); } },
        { "Loops/Memphis Drum Loop 135 BPM.wav", [=] { return lofi(loop(135, { { kick1(), "X.....X.X......." "X..X..X.X....x.." }, { snare1(), "....X.......X...", 0.8f }, { closed(), "xoxoxoxoxoxoxoxo", 0.35f }, { bell(), "x..x..x.........", 0.2f } }, 0.12f), 7000.f); } },
        { "Loops/Cowbell Melody 150 BPM.wav", [=] { auto n = [](float st) { const float r = std::pow(2.f, st / 12.f); return drive(cowbell(523.25f * r, 776.f * r, 8.f, 0.4), 2.f, 0.85f); }; return loop(150, { { n(0), "X..x......X....." "X..x............" }, { n(3), "......X........." "......X........." }, { n(-2), "............X..." "..........X....." }, { n(7), "................" ".............X.." } }); } },
    };
}

} // namespace halfstar::soundgen

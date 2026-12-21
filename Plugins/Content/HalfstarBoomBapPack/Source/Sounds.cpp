// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Boom Bap Pack: every sound is synthesized here at build time.
#include "halfstar/soundgen/Genres.h"

namespace halfstar::soundgen {

std::vector<Sound> sounds() {
    const auto dust = [](Buf b, float cutoff) { return lofi(crush(std::move(b), 2, 12.f), cutoff); };
    const auto kick1 = [=] { return dust(kick({ 55, 130, 30, 9.f, 0.5f, 2.2f, 0.35 }), 5000.f); };
    const auto snare1 = [=] { return dust(room(snare2({ 195, 100, 1.f, 18, 1.1f, 13, 4300, 0.9f, 0.35 }), 0.5f, 0.45f, 0.4f, 0.3), 7500.f); };
    const auto closed = [=] { return dust(hat(0.1, 48.f, 6200.f, 0.1f), 9000.f); };
    const auto open = [=] { return dust(hat(0.35, 11.f, 6000.f, 0.1f), 9000.f); };
    return {
        { "Kicks/Kick Dusty.wav", kick1 },
        { "Kicks/Kick Round.wav", [=] { return dust(kick({ 48, 90, 22, 7.f, 0.25f, 1.6f, 0.45 }), 3500.f); } },
        { "Kicks/Kick Knock.wav", [=] { return dust(clip(kick({ 62, 180, 40, 13.f, 0.8f, 2.f, 0.25 }), 1.8f), 6000.f); } },
        { "Snares/Snare Crack.wav", snare1 },
        { "Snares/Snare Fat.wav", [=] { return dust(snare2({ 165, 70, 1.3f, 14, 0.9f, 11, 3600, 0.6f, 0.45 }), 6500.f); } },
        { "Snares/Rim Dusty.wav", [=] { return dust(rim(1500.f, 480.f), 6000.f); } },
        { "Hats/Closed Hat.wav", closed },
        { "Hats/Open Hat.wav", open },
        { "Hats/Ride.wav", [=] { return dust(ride(), 8000.f); } },
        { "Percussion/Shaker.wav", [=] { return dust(shaker(), 8000.f); } },
        { "Percussion/Conga.wav", [=] { return dust(hand(240, 14, 0.4f), 6000.f); } },
        { "Bass/Upright Thump (C).wav", [=] { return dust(tonal(74, 65.4f, 40, 3.2f, 1.2), 1800.f); } },
        { "FX/Vinyl Crackle (loop).wav", vinyl },
        { "FX/Scratch.wav", [] { Buf b(0.45); Rng r; Svf f; for (int i = 0; i < b.n(); ++i) { const float t = b.t(i), p = std::abs(std::sin(t * 14.f)); if ((i & 7) == 0) f.set(SR, 400.f + 3500.f * p, 0.75f); b.set(i, f.process(r.next(), 2) * p); } b.normalize(0.7f); return b; } },
        { "Loops/Boom Bap Break 90 BPM.wav", [=] { return loop(90, { { kick1(), "X......x..X....." "X..x......X..x.." }, { snare1(), "....X.......X..o" "....X..o....X..." }, { closed(), "x.x.x.x.x.x.x.x.", 0.4f }, { open(), "................" "..............x.", 0.35f } }, 0.32f); } },
        { "Loops/Boom Bap Break 84 BPM.wav", [=] { return loop(84, { { kick1(), "X.x.......X....." "X.x....x..X....." }, { snare1(), "....X.......X...", 0.85f }, { closed(), "xoxoxoxoxoxoxoxo", 0.35f } }, 0.4f); } },
    };
}

} // namespace halfstar::soundgen

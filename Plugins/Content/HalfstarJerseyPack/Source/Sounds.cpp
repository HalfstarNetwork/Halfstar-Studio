// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Jersey & Club Pack: every sound is synthesized here at build time.
#include "halfstar/soundgen/Genres.h"

namespace halfstar::soundgen {

std::vector<Sound> sounds() {
    const auto kick1 = [] { return clip(kick({ 50, 260, 40, 7.f, 0.8f, 3.4f, 0.4 }), 2.4f); };
    const auto clap1 = [] { return clip(clap(1300.f, 18.f, 0.35), 1.6f); };
    const auto closed = [] { return hat(0.06, 85.f, 9000.f, 0.15f); };
    const auto squeak = [] { Buf b(0.22); double ph = 0; for (int i = 0; i < b.n(); ++i) { const float t = b.t(i); ph += (1050.f + 700.f * std::sin(t * 14.f)) / SR; b.set(i, std::sin(float(ph) * TWO_PI + 0.8f * std::sin(float(ph) * TWO_PI * 2.f)) * std::sin(std::min(1.f, t / 0.22f) * PI)); } b.normalize(0.7f); return b; };
    const auto hey = [] { return clip(vox(55, kEh, 0.22, 6.f), 1.5f); };
    return {
        { "Kicks/Kick Jersey.wav", kick1 },
        { "Kicks/Kick Hyper.wav", [] { return clip(kick({ 58, 420, 50, 8.f, 1.f, 8.f, 0.35 }), 5.f); } },
        { "Claps/Clap Club.wav", clap1 },
        { "Claps/Snare Hyper.wav", [] { return clip(snare2({ 280, 220, 1.1f, 18, 1.2f, 16, 6500, 1.f, 0.3 }), 3.f); } },
        { "Hats/Closed Hat.wav", closed },
        { "Hats/Open Hat.wav", [] { return hat(0.25, 15.f, 8800.f, 0.15f); } },
        { "Percussion/Bed Squeak.wav", squeak },
        { "Percussion/Metal Ping.wav", [] { return metal(1900, 12, 0.7f, 0.4); } },
        { "Vocals/Chop Hey.wav", hey },
        { "Vocals/Chop Ah (C).wav", [] { return vox(72, kAh, 0.25, 2.f); } },
        { "Vocals/Chop Ooh (C).wav", [] { return room(vox(72, kOoh, 0.5, -1.f), 1.0f, 0.35f); } },
        { "Synths/Hyper Stab (C).wav", [] { return clip(stab({ 60, 64, 67, 72 }, 9000, 6.f, 0.5, 7), 2.f); } },
        { "Bass/808 Club (C).wav", [] { return clip(bass808(4.f, 2.0f), 1.6f); } },
        { "Loops/Jersey Loop 140 BPM.wav", [=] { return loop(140, { { kick1(), "X...X...X..X..X." }, { clap1(), "....x.......x...", 0.55f }, { closed(), "x.x.x.x.x.x.x.x.", 0.28f }, { squeak(), "..x...x....x..x.", 0.3f, 0.3f }, { hey(), "................" "............x...", 0.4f } }); } },
        { "Loops/Hyper Loop 160 BPM.wav", [=] { return loop(160, { { clip(kick({ 58, 420, 50, 8.f, 1.f, 8.f, 0.35 }), 5.f), "X.....X.X..X...." }, { clap1(), "....X.......X...", 0.7f }, { closed(), "xxxoxxxoxxxoxxxo", 0.3f } }); } },
    };
}

} // namespace halfstar::soundgen

// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Bass Music Pack: every sound is synthesized here at build time.
#include "halfstar/soundgen/Genres.h"

namespace halfstar::soundgen {

std::vector<Sound> sounds() {
    const auto kick1 = [] { return clip(kick({ 56, 240, 55, 12.f, 0.7f, 2.f, 0.25 }), 1.8f); };
    const auto snare1 = [] { return clip(snare2({ 200, 160, 1.2f, 20, 1.1f, 15, 5200, 1.f, 0.35 }), 1.7f); };
    const auto snareDub = [] { return clip(room(snare2({ 185, 180, 1.4f, 14, 1.2f, 9, 4600, 1.f, 0.5 }), 1.0f, 0.5f), 1.8f); };
    const auto closed = [] { return hat(0.06, 75.f, 8500.f, 0.2f); };
    const auto rideHat = [] { return cut(ride(), 0.5, 0.2); };
    const auto ghost = [] { return level(eq(snare2({ 210, 60, 0.8f, 30, 0.6f, 26, 4200, 0.3f, 0.18 }), Biquad::HighPass, 180), 0.6f); };
    return {
        { "Kicks/Kick DnB.wav", kick1 },
        { "Kicks/Kick Dubstep.wav", [] { return clip(kick({ 48, 260, 42, 8.f, 0.8f, 2.6f, 0.4 }), 2.f); } },
        { "Snares/Snare DnB.wav", snare1 },
        { "Snares/Snare Dubstep.wav", snareDub },
        { "Snares/Snare Ghost.wav", ghost },
        { "Hats/Closed Hat.wav", closed },
        { "Hats/Ride.wav", rideHat },
        { "Hats/Crash.wav", [] { return crash(1.5f, 2.6); } },
        { "Bass/Reese (C).wav", [] { return reese(36, 3.0); } },
        { "Bass/Reese Dark (C).wav", [] { return reese(36, 3.0, 320.f, 0.12f, 2.6f); } },
        { "Bass/Growl Slow (C).wav", [] { return growl(36, 2.33f, 1.72, 3.f); } },
        { "Bass/Growl Fast (C).wav", [] { return clip(growl(36, 7.f, 0.86, 5.f), 1.8f, 0.6f); } },
        { "Bass/Yoi (C).wav", [] { return clip(growl(36, 1.2f, 0.83, 7.f), 2.2f, 0.6f); } },
        { "Bass/Sub (C).wav", [] { return bass808(1.05f, 0.4f); } },
        { "FX/Riser.wav", [] { return riser(3.4); } },
        { "FX/Downlifter.wav", [] { return downlifter(3.0); } },
        { "FX/Impact.wav", impact },
        { "FX/Laser.wav", [] { return drive(tonal(3200, 90, 14, 5, 0.7), 2.f); } },
        { "Loops/DnB Break 174 BPM.wav", [=] { return loop(174, { { kick1(), "X.........X....." "X.........X..x.." }, { snare1(), "....X.......X..." , 0.85f }, { ghost(), ".......o.o......" ".......o.o.....o", 0.5f }, { closed(), "x.x.x.x.x.x.x.x.", 0.35f }, { rideHat(), "x...x...x...x...", 0.2f } }, 0.06f); } },
        { "Loops/Jungle Break 165 BPM.wav", [=] { return drive(loop(165, { { kick1(), "X.X.......X....." "X.X....X..X....." }, { snare1(), "....X..o.o..X..o" "....X..o.X....X." , 0.8f }, { closed(), "xoxoxoxoxoxoxoxo", 0.4f } }, 0.14f), 1.8f); } },
        { "Loops/Dubstep Drums 140 BPM.wav", [=] { return loop(140, { { clip(kick({ 48, 260, 42, 8.f, 0.8f, 2.6f, 0.4 }), 2.f), "X.........X....." "X..x............" }, { snareDub(), "........X.......", 0.9f }, { closed(), "x..x..x.x..x..xo", 0.3f } }); } },
    };
}

} // namespace halfstar::soundgen

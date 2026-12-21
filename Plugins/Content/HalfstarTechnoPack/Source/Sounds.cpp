// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Techno Pack: every sound is synthesized here at build time.
#include "halfstar/soundgen/Genres.h"

namespace halfstar::soundgen {

std::vector<Sound> sounds() {
    const auto kick1 = [] { return clip(kick({ 47, 200, 48, 6.5f, 0.4f, 2.6f, 0.4 }), 1.6f); };
    const auto rumble = [] { Buf k = clip(kick({ 47, 200, 48, 6.5f, 0.4f, 2.6f, 0.45 }), 1.6f); Buf r = eq(eq(room(k, 1.6f, 2.5f, 0.75f, 0.1), Biquad::LowPass, 120, 0.8f), Biquad::HighPass, 32); return level(add(cut(std::move(r), 0.46), k, 1.f), 0.95f); };
    const auto closed = [] { return hat(0.06, 85.f, 9500.f, 0.35f); };
    const auto open = [] { return hat(0.25, 15.f, 8800.f, 0.35f); };
    const auto tick = [] { return metal(2300, 45, 0.7f, 0.12); };
    const auto tom = [] { return drive(tonal(160, 88, 22, 9, 0.4), 1.8f); };
    return {
        { "Kicks/Kick Techno.wav", kick1 },
        { "Kicks/Kick Rumble.wav", rumble },
        { "Kicks/Kick Hard.wav", [] { return clip(kick({ 52, 320, 60, 5.f, 0.9f, 7.f, 0.42 }), 4.f); } },
        { "Kicks/Kick Distorted.wav", [] { return clip(eq(clip(kick({ 50, 280, 50, 4.f, 0.8f, 9.f, 0.45 }), 5.f), Biquad::Peak, 220, 1.f, 5.f), 1.8f); } },
        { "Claps/Clap Reverb.wav", [] { return room(clap(1050.f, 12.f, 0.4), 1.6f, 0.6f, 0.3f, 1.0); } },
        { "Claps/Snare Industrial.wav", [] { return clip(room(snare2({ 150, 60, 0.7f, 20, 1.2f, 11, 3800, 0.6f, 0.4 }), 0.9f, 0.6f), 2.f); } },
        { "Hats/Closed Hat.wav", closed },
        { "Hats/Open Hat.wav", open },
        { "Hats/Ride.wav", [] { return drive(ride(), 2.5f, 0.75f); } },
        { "Percussion/Metal Tick.wav", tick },
        { "Percussion/Metal Hit.wav", [] { return room(metal(410, 7, 0.85f, 0.7), 1.4f, 0.5f); } },
        { "Percussion/Tom Low.wav", tom },
        { "Synths/Acid Hit (C).wav", [] { Buf b(0.5); Osc o; float tri = 0; Svf f; for (int i = 0; i < b.n(); ++i) { const float t = b.t(i); if ((i & 7) == 0) f.set(SR, 180.f + 3800.f * std::exp(-t * 14.f), 0.9f); b.set(i, std::tanh(f.process(o.next(0, midiToHz(36) / SR, tri)) * 3.f) * std::exp(-t * 5.f)); } b.normalize(0.85f); return b; } },
        { "Synths/Rave Hoover (C).wav", [] { return room(drive(add(stab({ 48, 55, 60 }, 6000, 1.2f, 1.2, 7, 0.1f), reese(36, 1.2, 1800.f, 0.35f), 0.6f), 1.8f), 1.0f, 0.3f); } },
        { "Synths/Dub Chord (Cm).wav", [] { return room(stab({ 48, 51, 55, 58 }, 1100, 7.f, 0.8, 3, 0.4f), 2.4f, 0.8f, 0.45f, 1.8); } },
        { "FX/Warehouse Drone.wav", [] { return drone(29, 8.0, 0.25f); } },
        { "FX/Riser.wav", [] { return riser(4.0); } },
        { "Loops/Techno Loop 132 BPM.wav", [=] { return loop(132, { { rumble(), "X...X...X...X..." }, { open(), "..x...x...x...x.", 0.38f }, { closed(), "xoxoxoxoxoxoxoxo", 0.22f }, { tick(), "...x..x....x..x." "..x..x..x..x..xo", 0.3f, 0.4f } }); } },
        { "Loops/Hard Techno Loop 150 BPM.wav", [=] { return loop(150, { { clip(kick({ 52, 320, 60, 5.f, 0.9f, 7.f, 0.38 }), 4.f), "X...X...X...X..." }, { open(), "..X...X...X...X.", 0.4f }, { tom(), "...x..x...x..x..", 0.25f, -0.2f } }); } },
        { "Loops/Metal Percussion Loop 134 BPM.wav", [=] { return loop(134, { { tick(), "x..x..x.x..x..xo", 0.7f, 0.35f }, { metal(1250, 30, 0.6f, 0.2), "..o..x....o..x..", 0.6f, -0.4f }, { closed(), "..x...x...x...x.", 0.5f } }); } },
    };
}

} // namespace halfstar::soundgen

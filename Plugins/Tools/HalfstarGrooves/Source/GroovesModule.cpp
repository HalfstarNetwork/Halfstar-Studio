// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Grooves — drum grooves by style for the Sequencer's Groove menu.
#include "core/Extensions.h"

namespace halfstar {

class GroovesModule : public Module {
public:
    void startup() override {
        // Sounds used when the project has no track for a role yet
        const QString hiphop = QStringLiteral("HalfstarHipHopKit"), drill = QStringLiteral("HalfstarDrillPack"), phonk = QStringLiteral("HalfstarPhonkPack"), boombap = QStringLiteral("HalfstarBoomBapPack"), lofi = QStringLiteral("HalfstarLofiKit"), afro = QStringLiteral("HalfstarAfroPack"),
                      house = QStringLiteral("HalfstarHousePack"), techno = QStringLiteral("HalfstarTechnoPack"), bassMusic = QStringLiteral("HalfstarBassMusicPack"), latin = QStringLiteral("HalfstarLatinPack"), synthwave = QStringLiteral("HalfstarSynthwavePack"),
                      jersey = QStringLiteral("HalfstarJerseyPack"), pop = QStringLiteral("HalfstarPopKit");
        auto& list = Extensions::get().grooves;
        // role, track name, library, file, steps (two bars at most; shorter rows repeat), volume, cut itself
        list.push_back({ "Bounce", "Trap", 140, 0.f, {
            { "kick", "Kick", hiphop, "Kick Hard.wav", "X......x..X..... X..x...x..X.....", 0.8f, false },
            { "clap", "Clap", hiphop, "Clap.wav", "........X.......", 0.8f, false },
            { "hat", "Hi-hat", hiphop, "Closed Hat.wav", "X.x.X.x.X.x.X.3. X.x.X.x4X.x.X.x2", 0.55f, true },
            { "openhat", "Open hat", hiphop, "Open Hat.wav", "......x......... ..............x.", 0.5f, false },
        } });
        list.push_back({ "Dark and slow", "Trap", 130, 0.f, {
            { "kick", "Kick", hiphop, "Kick.wav", "X..........x.... X.....x...x.....", 0.8f, false },
            { "snare", "Snare", hiphop, "Snare.wav", "........X.......", 0.8f, false },
            { "hat", "Hi-hat", hiphop, "Closed Hat.wav", "x.x.x.x.x.x.x.x. x.x.x.6.x.x.x.x.", 0.5f, true },
            { "rim", "Rim", hiphop, "Rim.wav", ".............o.. .....o..........", 0.45f, false },
        } });
        list.push_back({ "Rage", "Trap", 155, 0.f, {
            { "kick", "Kick", hiphop, "Kick Hard.wav", "X..X......X..X..", 0.8f, false },
            { "clap", "Clap", hiphop, "Clap.wav", "........X.......", 0.8f, false },
            { "hat", "Hi-hat", hiphop, "Closed Hat.wav", "XxXxXxXxXxXxXxXx XxXxXxXxXxXx3.3.", 0.5f, true },
        } });
        list.push_back({ "UK drill", "Drill", 142, 0.f, {
            { "kick", "Kick", drill, "Kicks/Kick Punch.wav", "X.........X..... X.....x...x..X..", 0.8f, false },
            { "snare", "Snare", drill, "Snares/Snare Dry.wav", "......X.......X. ......X......X..", 0.8f, false },
            { "hat", "Hi-hat", drill, "Hats/Closed Hat.wav", "X..3..X.X..x..X. X..x..3.X..x..xx", 0.55f, true },
            { "perc", "Perc", drill, "Percussion/Perc Metal.wav", "...o......o..... ....o......o.o..", 0.4f, false },
        } });
        list.push_back({ "NY bounce", "Drill", 144, 0.f, {
            { "kick", "Kick", drill, "Kicks/Kick Short.wav", "X..X..X...X..X.. X..X......X..X..", 0.8f, false },
            { "clap", "Clap", drill, "Snares/Clap Tight.wav", "......X.......X.", 0.8f, false },
            { "hat", "Hi-hat", drill, "Hats/Closed Hat.wav", "x..x..x.x..x..x.", 0.55f, true },
            { "openhat", "Open hat", drill, "Hats/Open Hat.wav", "................ ..........x.....", 0.45f, false },
        } });
        list.push_back({ "Drift", "Phonk", 150, 0.f, {
            { "kick", "Kick", phonk, "Kicks/Kick Drift.wav", "X..X..X...X..X..", 0.8f, false },
            { "clap", "Clap", phonk, "Snares/Clap Crushed.wav", "....X.......X...", 0.75f, false },
            { "hat", "Hi-hat", phonk, "Hats/Closed Hat.wav", "x.x.x.x.x.x.x.xx", 0.45f, true },
            { "perc", "Cowbell", phonk, "Cowbells/Cowbell Drive (C5).wav", "X..x..x...x..x..", 0.5f, false },
        } });
        list.push_back({ "Memphis", "Phonk", 135, 0.15f, {
            { "kick", "Kick", phonk, "Kicks/Kick Memphis.wav", "X.....X.X....... X..X..X.X....x..", 0.8f, false },
            { "snare", "Snare", phonk, "Snares/Snare Tape.wav", "....X.......X...", 0.8f, false },
            { "hat", "Hi-hat", phonk, "Hats/Closed Hat.wav", "xoxoxoxoxoxoxoxo", 0.45f, true },
        } });
        list.push_back({ "Head nod", "Boom bap", 90, 0.5f, {
            { "kick", "Kick", boombap, "Kicks/Kick Dusty.wav", "X......x..X..... X..x......X..x..", 0.8f, false },
            { "snare", "Snare", boombap, "Snares/Snare Crack.wav", "....X.......X..o ....X..o....X...", 0.8f, false },
            { "hat", "Hi-hat", boombap, "Hats/Closed Hat.wav", "x.x.x.x.x.x.x.x.", 0.5f, true },
            { "openhat", "Open hat", boombap, "Hats/Open Hat.wav", "................ ..............x.", 0.4f, false },
        } });
        list.push_back({ "Sleepy", "Lo-fi", 78, 0.45f, {
            { "kick", "Kick", lofi, "Kick.wav", "X......o..X.....", 0.8f, false },
            { "snare", "Snare", lofi, "Snare.wav", "....X.......X...", 0.7f, false },
            { "hat", "Hi-hat", lofi, "Closed Hat.wav", "o.x.o.x.o.x.o.x.", 0.45f, true },
            { "shaker", "Shaker", lofi, "Shaker.wav", "..o...o...o...o.", 0.35f, false },
        } });
        list.push_back({ "Lagos", "Afrobeats", 104, 0.15f, {
            { "kick", "Kick", afro, "Kicks/Kick Afro.wav", "X.....X.X.......", 0.8f, false },
            { "rim", "Rim", afro, "Snares/Rim Afro.wav", "...X..X....X..X.", 0.6f, false },
            { "shaker", "Shaker", afro, "Hats/Shaker.wav", "XoxoXoxoXoxoXoxo", 0.45f, false },
            { "perc", "Conga", afro, "Percussion/Conga Low.wav", "..o..x....o..x.x", 0.5f, false },
        } });
        list.push_back({ "Log drum", "Amapiano", 112, 0.1f, {
            { "kick", "Kick", afro, "Kicks/Kick Soft.wav", "X...X...X...X...", 0.8f, false },
            { "shaker", "Shaker", afro, "Hats/Shaker.wav", "xoXoxoXoxoXoxoXo", 0.45f, false },
            { "rim", "Rim", afro, "Snares/Rim Afro.wav", "...x..x...x.....", 0.5f, false },
            { "bass", "Log drum", afro, "Log Drums/Log Drum (C).wav", "...X..X....X..X. ...X..X.X..X..X.", 0.85f, true },
            { "perc", "Bongo", afro, "Percussion/Bongo.wav", "..o....o.o....oo", 0.4f, false },
        } });
        list.push_back({ "Four on the floor", "House", 124, 0.12f, {
            { "kick", "Kick", house, "Kicks/Kick House.wav", "X...X...X...X...", 0.8f, false },
            { "clap", "Clap", house, "Claps/Clap Classic.wav", "....X.......X...", 0.65f, false },
            { "openhat", "Open hat", house, "Hats/Open Hat.wav", "..x...x...x...x.", 0.5f, true },
            { "hat", "Hi-hat", house, "Hats/Closed Hat.wav", "xo.oxo.oxo.oxo.o", 0.35f, false },
            { "shaker", "Shaker", house, "Hats/Shaker.wav", "xoXoxoXoxoXoxoXo", 0.3f, false },
        } });
        list.push_back({ "Tech house", "House", 128, 0.08f, {
            { "kick", "Kick", house, "Kicks/Kick Tech.wav", "X...X...X...X...", 0.8f, false },
            { "clap", "Clap", house, "Claps/Clap Dry.wav", "....X.......X..o", 0.65f, false },
            { "hat", "Hi-hat", house, "Hats/Closed Hat.wav", "..x...x...x...x.", 0.5f, false },
            { "perc", "Perc", house, "Percussion/Tom Perc.wav", "x..x..x...x..x.o x..x..x...xx.x..", 0.5f, false },
        } });
        list.push_back({ "2-step", "UK garage", 132, 0.4f, {
            { "kick", "Kick", house, "Kicks/Kick Deep.wav", "X.........X..... X..x......X.....", 0.8f, false },
            { "snare", "Snare", house, "Claps/Snare 909.wav", "....X.......X...", 0.7f, false },
            { "hat", "Hi-hat", house, "Hats/Closed Hat.wav", "x.xox.xxx.xox.xo", 0.45f, true },
            { "perc", "Woodblock", house, "Percussion/Woodblock.wav", "..o....x..o.....", 0.4f, false },
        } });
        list.push_back({ "Warehouse", "Techno", 132, 0.f, {
            { "kick", "Kick", techno, "Kicks/Kick Rumble.wav", "X...X...X...X...", 0.8f, false },
            { "openhat", "Open hat", techno, "Hats/Open Hat.wav", "..x...x...x...x.", 0.5f, true },
            { "hat", "Hi-hat", techno, "Hats/Closed Hat.wav", "xoxoxoxoxoxoxoxo", 0.35f, false },
            { "perc", "Metal", techno, "Percussion/Metal Tick.wav", "...x..x....x..x. ..x..x..x..x..xo", 0.4f, false },
        } });
        list.push_back({ "Hard", "Techno", 150, 0.f, {
            { "kick", "Kick", techno, "Kicks/Kick Hard.wav", "X...X...X...X...", 0.8f, false },
            { "openhat", "Open hat", techno, "Hats/Open Hat.wav", "..X...X...X...X.", 0.5f, true },
            { "clap", "Clap", techno, "Claps/Snare Industrial.wav", "....x.......x...", 0.5f, false },
        } });
        list.push_back({ "Roller", "Drum & bass", 174, 0.05f, {
            { "kick", "Kick", bassMusic, "Kicks/Kick DnB.wav", "X.........X..... X.........X..x..", 0.8f, false },
            { "snare", "Snare", bassMusic, "Snares/Snare DnB.wav", "....X..o.o..X... ....X..o.o..X..o", 0.8f, false },
            { "hat", "Hi-hat", bassMusic, "Hats/Closed Hat.wav", "x.x.x.x.x.x.x.x.", 0.45f, true },
        } });
        list.push_back({ "Half-time", "Dubstep", 140, 0.f, {
            { "kick", "Kick", bassMusic, "Kicks/Kick Dubstep.wav", "X.........X..... X..x............", 0.8f, false },
            { "snare", "Snare", bassMusic, "Snares/Snare Dubstep.wav", "........X.......", 0.8f, false },
            { "hat", "Hi-hat", bassMusic, "Hats/Closed Hat.wav", "x..x..x.x..x..xo", 0.45f, true },
        } });
        list.push_back({ "Dembow", "Reggaeton", 95, 0.f, {
            { "kick", "Kick", latin, "Kicks/Kick Perreo.wav", "X...X...X...X...", 0.8f, false },
            { "snare", "Snare", latin, "Snares/Dembow Snare.wav", "...X..X....X..X.", 0.75f, false },
            { "hat", "Hi-hat", latin, "Hats/Closed Hat.wav", "x.x.x.x.x.x.x.x.", 0.4f, false },
        } });
        list.push_back({ "Outrun", "Synthwave", 105, 0.f, {
            { "kick", "Kick", synthwave, "Kicks/Kick 80s.wav", "X...X...X...X...", 0.8f, false },
            { "snare", "Snare", synthwave, "Snares/Snare Gated.wav", "....X.......X...", 0.8f, false },
            { "hat", "Hi-hat", synthwave, "Hats/Closed Hat.wav", "x.x.x.x.x.x.x.x.", 0.45f, true },
            { "perc", "Tom", synthwave, "Toms/Tom Mid.wav", "................ ..........x.x.x.", 0.55f, false },
        } });
        list.push_back({ "Club bounce", "Jersey club", 140, 0.f, {
            { "kick", "Kick", jersey, "Kicks/Kick Jersey.wav", "X...X...X..X..X.", 0.8f, false },
            { "clap", "Clap", jersey, "Claps/Clap Club.wav", "....x.......x...", 0.6f, false },
            { "hat", "Hi-hat", jersey, "Hats/Closed Hat.wav", "x.x.x.x.x.x.x.x.", 0.4f, false },
            { "perc", "Bed squeak", jersey, "Percussion/Bed Squeak.wav", "..x...x....x..x.", 0.4f, false },
        } });
        list.push_back({ "Radio", "Pop", 110, 0.f, {
            { "kick", "Kick", pop, "Kick.wav", "X.....X.X....... X.....X.X..x....", 0.8f, false },
            { "snare", "Snare", pop, "Snare.wav", "....X.......X...", 0.8f, false },
            { "hat", "Hi-hat", pop, "Closed Hat.wav", "x.x.x.x.x.x.x.x.", 0.45f, false },
            { "shaker", "Tambourine", pop, "Tambourine.wav", "....x.......x...", 0.4f, false },
        } });
        list.push_back({ "Slow jam", "R&B", 72, 0.25f, {
            { "kick", "Kick", pop, "Kick.wav", "X..x......X..... X..x...x..X.....", 0.8f, false },
            { "clap", "Snap", pop, "Snap.wav", "....X.......X...", 0.7f, false },
            { "hat", "Hi-hat", pop, "Closed Hat.wav", "x.xox.x.x.x3x.x.", 0.45f, true },
        } });
    }
};

HALFSTAR_IMPLEMENT_MODULE(GroovesModule, "HalfstarGrooves");

} // namespace halfstar

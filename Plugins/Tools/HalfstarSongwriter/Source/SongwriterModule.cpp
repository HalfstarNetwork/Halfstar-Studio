// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Songwriter — chord progressions, basslines and melodies in key, for the
// Piano roll's Tools menu.
#include "Songwriter.h"
#include "core/Extensions.h"
#include "core/NoteEdits.h"

namespace halfstar {

class SongwriterModule : public Module {
public:
    void startup() override {
        using namespace songwriter;
        auto& tools = Extensions::get().noteTools;
        auto add = [&tools](const QString& path, const QString& label, std::function<void(std::vector<Note>&, const NoteToolContext&)> fn) {
            tools.push_back({ path, label, false, std::move(fn) });
        };
        // It counts in 4/4, whatever the song does
        auto write = [&add](const QString& path, const QString& label, std::function<void(std::vector<Note>&, const NoteToolContext&)> fn) {
            add(path, label, [fn = std::move(fn)](std::vector<Note>& n, const NoteToolContext& song) {
                NoteToolContext c = song;
                c.lengthTicks = noteedits::lengthInFour(song.lengthTicks, song.barTicks);
                c.harmony = noteedits::toFour(song.harmony, song.barTicks);
                n = noteedits::toFour(n, song.barTicks);
                fn(n, c);
                n = noteedits::fromFour(n, song.barTicks);
            });
        };
        for (const auto& p : progressions())
            write(QStringLiteral("Write chords/%1/%2").arg(QString::fromUtf8(p.style), QString::fromUtf8(p.name)), QStringLiteral("Write chords"),
                [&p](std::vector<Note>& n, const NoteToolContext& c) { n = writeProgression(p, c.scaleRoot, c.scale); });

        // Chords to follow: those of the other tracks, or the notes already in this clip
        auto chordsFor = [](const std::vector<Note>& own, const NoteToolContext& c) {
            auto chords = findChords(c.harmony, c.lengthTicks);
            if (chords.empty()) chords = findChords(own, c.lengthTicks);
            if (chords.empty()) {
                const Key key(c.scaleRoot, c.scale, true);
                chords.push_back({ 0, c.lengthTicks, key.root % 12, { key.note(0, 48), key.note(2, 48), key.note(4, 48) } });
            }
            return chords;
        };
        for (int i = 0; i < int(BassStyle::Count); ++i)
            write(QStringLiteral("Write a bassline/") + bassStyleName(BassStyle(i)), QStringLiteral("Write a bassline"),
                [i, chordsFor](std::vector<Note>& n, const NoteToolContext& c) {
                    n = writeBass(BassStyle(i), chordsFor(n, c), Key(c.scaleRoot, c.scale, true), c.seed);
                });
        for (int i = 0; i < int(MelodyStyle::Count); ++i)
            write(QStringLiteral("Write a melody/") + melodyStyleName(MelodyStyle(i)), QStringLiteral("Write a melody"),
                [i, chordsFor](std::vector<Note>& n, const NoteToolContext& c) {
                    n = writeMelody(MelodyStyle(i), chordsFor(n, c), Key(c.scaleRoot, c.scale, true), c.lengthTicks, c.seed);
                });

        add(QStringLiteral("Strum/Down, fast"), QStringLiteral("Strum"), [](auto& n, const auto&) { strum(n, 2); });
        add(QStringLiteral("Strum/Down, slow"), QStringLiteral("Strum"), [](auto& n, const auto&) { strum(n, 6); });
        add(QStringLiteral("Strum/Up, fast"), QStringLiteral("Strum"), [](auto& n, const auto&) { strum(n, -2); });
        add(QStringLiteral("Strum/Up, slow"), QStringLiteral("Strum"), [](auto& n, const auto&) { strum(n, -6); });
        add(QStringLiteral("Chop/1/8"), QStringLiteral("Chop"), [](auto& n, const auto&) { chop(n, PPQ / 2); });
        add(QStringLiteral("Chop/1/16"), QStringLiteral("Chop"), [](auto& n, const auto&) { chop(n, PPQ / 4); });
        add(QStringLiteral("Chop/1/16 triplet"), QStringLiteral("Chop"), [](auto& n, const auto&) { chop(n, PPQ / 6); });
        add(QStringLiteral("Chop/1/32"), QStringLiteral("Chop"), [](auto& n, const auto&) { chop(n, PPQ / 8); });
        for (const auto& [name, degrees] : { std::pair("A third above", 2), { "A third below", -2 }, { "A fourth below", -3 }, { "A sixth above", 5 }, { "A sixth below", -5 } })
            add(QStringLiteral("Add a second voice/") + QLatin1String(name), QStringLiteral("Second voice"), [degrees](auto& n, const auto& c) { addVoice(n, Key(c.scaleRoot, c.scale, true), degrees); });
        add(QStringLiteral("Transform/Add an octave above"), QStringLiteral("Add octave"), [](auto& n, const auto&) { addOctave(n, 12); });
        add(QStringLiteral("Transform/Add an octave below"), QStringLiteral("Add octave"), [](auto& n, const auto&) { addOctave(n, -12); });
        add(QStringLiteral("Transform/Turn upside down"), QStringLiteral("Turn upside down"),
            [](auto& n, const auto& c) { mirror(n, Key(c.scaleRoot, c.scale, true)); });
        add(QStringLiteral("Transform/Play backwards"), QStringLiteral("Play backwards"), [](auto& n, const auto&) { reverse(n); });
        add(QStringLiteral("Transform/Twice as fast"), QStringLiteral("Twice as fast"), [](auto& n, const auto&) { stretch(n, 0.5); });
        add(QStringLiteral("Transform/Twice as slow"), QStringLiteral("Twice as slow"), [](auto& n, const auto&) { stretch(n, 2.0); });
        add(QStringLiteral("Transform/Fit to the scale"), QStringLiteral("Fit to the scale"),
            [](auto& n, const auto& c) { fitToScale(n, Key(c.scaleRoot, c.scale, true)); });
        add(QStringLiteral("Velocity/Fade in"), QStringLiteral("Velocity"), [](auto& n, const auto&) { velocityRamp(n, 0.3f, 1.f); });
        add(QStringLiteral("Velocity/Fade out"), QStringLiteral("Velocity"), [](auto& n, const auto&) { velocityRamp(n, 1.f, 0.3f); });
    }
};

HALFSTAR_IMPLEMENT_MODULE(SongwriterModule, "HalfstarSongwriter");

} // namespace halfstar

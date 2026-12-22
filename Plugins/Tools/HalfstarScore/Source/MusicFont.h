// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// The signs of music, from the Bravura font (SMuFL). They are drawn as shapes: the same on the
// screen, at any size, and on paper. Sizes are in staff spaces.
#include <QPainterPath>
#include <QRawFont>
#include <QString>
#include <unordered_map>

namespace halfstar::score {

namespace glyph {
enum : char32_t {
    Brace = 0xE000, GClef = 0xE050, GClef8vb = 0xE052, GClef8va = 0xE053, FClef = 0xE062, FClef8vb = 0xE064, PercussionClef = 0xE069,
    Time0 = 0xE080, WholeHead = 0xE0A2, HalfHead = 0xE0A3, BlackHead = 0xE0A4, CrossHead = 0xE0A9, Dot = 0xE1E7, Tremolo1 = 0xE220,
    Flat = 0xE260, Natural = 0xE261, Sharp = 0xE262, DoubleSharp = 0xE263, DoubleFlat = 0xE264,
    Flag8Up = 0xE240, Flag8Down = 0xE241, Flag16Up = 0xE242, Flag16Down = 0xE243, Flag32Up = 0xE244, Flag32Down = 0xE245,
    RestWhole = 0xE4E3, RestHalf = 0xE4E4, RestQuarter = 0xE4E5, Rest8 = 0xE4E6, Rest16 = 0xE4E7, Rest32 = 0xE4E8,
    AccentAbove = 0xE4A0, AccentBelow = 0xE4A1, StaccatoAbove = 0xE4A2, StaccatoBelow = 0xE4A3, TenutoAbove = 0xE4A4, TenutoBelow = 0xE4A5,
    Triplet3 = 0xE883, MetronomeQuarter = 0xECA5, NoteWhole = 0xE1D2, NoteHalf = 0xE1D3, NoteQuarter = 0xE1D5, Note8 = 0xE1D7, Note16 = 0xE1D9, Note32 = 0xE1DB,
};
}

class MusicFont {
public:
    static MusicFont& get();
    bool load(const QString& file);
    bool loaded() const { return m_font.isValid(); }
    const QPainterPath& path(char32_t sign);        // the origin is on the line the sign belongs to

private:
    QRawFont m_font;
    std::unordered_map<char32_t, QPainterPath> m_paths;
};

} // namespace halfstar::score

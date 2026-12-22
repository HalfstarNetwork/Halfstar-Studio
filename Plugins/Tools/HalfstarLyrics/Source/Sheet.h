// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// The words of the song on paper, with the chords over the syllables where they change: to print, to
// play from, and for the applications of musicians (ChordPro)
#include "Words.h"

#include <QColor>
#include <QPainter>

namespace halfstar::lyrics {

struct SheetOptions {
    bool chords = true;
    int capo = 0;               // the chords are written as they are played on the guitar, this many frets lower
    QString artist;
};

struct SheetLine {
    struct Chord { int at; QString name; };     // over this character
    QString text;
    bool heading = false;
    std::vector<Chord> chords;
    QString bars;               // of a part without words: "| Am  F | C |"
};

struct Sheet {
    QString title, artist, key;
    double bpm = 0;
    int capo = 0;
    std::vector<SheetLine> lines;
};

// The project is locked by the caller
Sheet makeSheet(const Project& p, const SheetOptions& options);
QString chordIn(const QString& name, int semitones, bool flats);        // "C#m/G#" two semitones lower, with flats: "Bm/F#"
QString toChordPro(const Sheet& s);
// The words of a ChordPro file: its chords are left out, its parts become headings
QString fromChordPro(const QString& file);

// A sheet laid out on pages of A4, in points
class SheetPages {
public:
    static constexpr double W = 595, H = 842;
    void lay(const Sheet& s);
    int count() const { return int(m_pages.size()); }
    int columns() const { return m_columns; }
    struct Ink { QColor text { 24, 24, 28 }, dim { 110, 110, 118 }, chord { 0, 95, 200 }; };
    void paint(QPainter& p, int page, const Ink& ink) const;
    bool writePdf(const QString& path, const QString& title) const;

private:
    enum class Kind { Title, Dim, Heading, Text, Chord };
    struct Item { double x, y; QString text; Kind kind; };
    static QFont font(Kind k);
    std::vector<std::vector<Item>> m_pages;
    int m_columns = 1;
};

} // namespace halfstar::lyrics

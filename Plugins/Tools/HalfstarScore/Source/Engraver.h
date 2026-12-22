// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// Puts a score on pages of paper: where each sign goes, and how it is drawn. Used by the editor and
// by the PDF export. Everything is measured in staff spaces (the gap between two lines).
#include "Notation.h"

#include <QColor>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <set>

class QPainter;

namespace halfstar::score {

struct Heading { QString title, subtitle, composer; };

class Engraver {
public:
    // An A4 sheet with staves of 7 mm. Full scores have smaller staves: more spaces to a sheet
    static constexpr double SHEET_W = 120, SHEET_H = 169.7;
    double density() const { return m_density; }        // 1: 7 mm staves; 2: half as high
    double pageWidth() const { return SHEET_W * m_density; }
    double pageHeight() const { return SHEET_H * m_density; }

    enum class Names { None, Letters, Syllables };          // in the heads: C D E, or Do Ré Mi
    void lay(const Score& score, const Heading& heading, Names names = Names::None);
    int pages() const { return m_pages; }
    const Score& score() const { return m_score; }

    struct Ink { QColor ink { 20, 20, 24 }, selected { 0, 110, 230 }, played { 214, 62, 90 }, paper { 253, 251, 245 }; };
    // One page, its corner at 0, 0; the painter counts in staff spaces
    void paint(QPainter& p, int page, const std::set<Source>& selection, int playedTick, const Ink& ink) const;

    // --- Finding things: positions on a page ---
    struct HeadBox { QRectF box; Head head; int tick; int length; };
    const HeadBox* headAt(int page, const QPointF& at) const;
    std::vector<const HeadBox*> headsIn(int page, const QRectF& r) const;
    struct Place { bool valid = false; int part = 0, staff = 0, bar = 0; double tick = 0; int line = 0; bool onColumn = false; int system = 0; };
    // The staff, the time and the line under a point
    Place placeAt(int page, const QPointF& at) const;
    struct Spot { int page = -1; double x = 0, top = 0, bottom = 0; };
    Spot spotOf(double tick) const;                         // the whole system at this time: playhead
    QPointF pointOf(const Place& place) const;              // centre of a head there, on the page of its system
    int pageOf(int system) const { return m_systems[size_t(system)].page; }
    double staffTop(int system, int part, int staff) const;

private:
    struct Column { int tick; double x; };
    struct BarBox { int bar; double x, w; std::vector<Column> columns; };       // columns end with the bar line
    struct System {
        int page = 0;
        double y = 0, left = 0, right = 0;
        double chords = 0, sections = 0, tempo = 0;     // how far above the first staff they are written
        std::vector<double> staves;
        double words = 0;       // how far under the top of the staff of the singer; 0: nobody sings here
        std::vector<BarBox> bars;
        double bottom() const { return y + (staves.empty() ? 0 : staves.back()) + 4; }
    };
    struct Sign {
        enum Kind { Glyph, Line, Beam, Tie, Text } kind;
        char32_t code = 0;
        QPointF a {}, b {};
        double size = 1;            // of a glyph or a text, thickness of a line, height of a tie
        QString text {};
        int align = 0;              // text: -1 left, 0 centre, 1 right
        bool bold = false, italic = false;
        bool light = false;         // a text on a black head
        bool boxed = false;
        Source source {};            // selected and played with it
        int from = -1, to = -1;     // ticks
    };
    void sign(int page, Sign s) { m_signs[size_t(page)].push_back(std::move(s)); }
    void glyphAt(int page, char32_t code, double x, double y, const Source& source = {}, int from = -1, int to = -1, double size = 1);
    void line(int page, QPointF a, QPointF b, double width);
    void drawBar(const System& sys, const BarBox& box, size_t staffIndex, const Staff& staff, double top);
    void drawVoice(const System& sys, const BarBox& box, const Staff& staff, const Voice& voice, bool two, double top);
    double columnX(const BarBox& box, int tick) const;
    double clefAndKeyWidth(bool first) const;
    void drawWords(const System& sys, double top);
    // Once the notes have their place: what goes over several of them
    void drawSlurs(size_t staffIndex);
    void drawDynamics(size_t staffIndex);
    double lowest(size_t staffIndex, size_t system, double from, double to) const;    // under the notes and the slurs, between two places

    bool layPages(const Heading& heading);          // false: a line of music is higher than the sheet

    Score m_score;
    double m_density = 1;
    Names m_names = Names::None;
    int m_pages = 0;
    std::vector<System> m_systems;
    std::vector<std::vector<Sign>> m_signs;         // of each page
    std::vector<std::vector<HeadBox>> m_heads;
    struct StaffRef { int part, staff; };
    std::vector<StaffRef> m_staves;
    const Staff& staffOf(size_t i) const { return m_score.parts[size_t(m_staves[i].part)].staves[size_t(m_staves[i].staff)]; }
    // The chords as they were drawn, with their stems and their signs
    struct Stop { size_t staff, system; int tick; double x, width, top, bottom; int up, stems; bool tied; std::vector<Source> sources; };
    std::vector<Stop> m_stops;
    struct Low { size_t staff, system; double from, to, y; };
    std::vector<Low> m_lows;                        // the slurs that hang under the notes
    size_t m_staffNow = 0, m_systemNow = 0;
};

} // namespace halfstar::score

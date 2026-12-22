// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "Engraver.h"
#include "MusicFont.h"

#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <algorithm>
#include <cmath>
#include <map>

namespace halfstar::score {

static constexpr double kHeadW = 1.18, kStem = 0.12, kStaffLine = 0.13, kLedger = 0.16, kBarLine = 0.16, kBeam = 0.5, kBeamGap = 0.75;

static double headWidth(const Value& v) { return v.base == 1 ? 1.69 : kHeadW; }
static double lineY(double top, int line) { return top + 4 - line * 0.5; }

// Room after a note: longer notes get more, but not as much as they last
static double roomFor(int ticks) { return 1.9 + 1.3 * std::log2(std::max(ticks, 12) / 12.0); }

static char32_t accidentalSign(Accidental a) {
    switch (a) {
    case Accidental::Sharp: return glyph::Sharp;
    case Accidental::Flat: return glyph::Flat;
    case Accidental::Natural: return glyph::Natural;
    case Accidental::DoubleSharp: return glyph::DoubleSharp;
    case Accidental::DoubleFlat: return glyph::DoubleFlat;
    default: return 0;
    }
}

static QFont textFont(bool bold = false, bool italic = false) {
    QFont f;
    f.setFamilies({ QStringLiteral("Georgia"), QStringLiteral("Times New Roman"), QStringLiteral("Liberation Serif"), QStringLiteral("DejaVu Serif") });
    f.setStyleHint(QFont::Serif);
    f.setPixelSize(100);        // a large size: letters keep their place whatever the zoom
    f.setBold(bold);
    f.setItalic(italic);
    return f;
}

static constexpr double kWords = 1.75;      // size of the words that are sung
static double wordWidth(const QString& text) { return QFontMetricsF(textFont()).horizontalAdvance(text) * kWords / 100; }

// ---------------------------------------------------------------------------
// Laying out
// ---------------------------------------------------------------------------
double Engraver::clefAndKeyWidth(bool first) const {
    int signs = 0;
    for (const Part& p : m_score.parts) signs = std::max(signs, std::abs(p.fifths));
    return 3.6 + signs * 1.0 + (signs ? 0.6 : 0) + (first ? (m_score.meter.beats > 9 ? 3.6 : 2.6) : 0);
}

void Engraver::glyphAt(int page, char32_t code, double x, double y, const Source& source, int from, int to, double size) {
    Sign s { Sign::Glyph };
    s.code = code;
    s.a = { x, y };
    s.size = size;
    s.source = source;
    s.from = from;
    s.to = to;
    sign(page, s);
}

void Engraver::line(int page, QPointF a, QPointF b, double width) {
    Sign s { Sign::Line };
    s.a = a;
    s.b = b;
    s.size = width;
    sign(page, s);
}

double Engraver::columnX(const BarBox& box, int tick) const {
    const auto& c = box.columns;
    for (size_t i = 0; i + 1 < c.size(); ++i)
        if (tick < c[i + 1].tick) return c[i].x + (c[i + 1].x - c[i].x) * double(tick - c[i].tick) / std::max(1, c[i + 1].tick - c[i].tick);
    return c.empty() ? box.x : c.back().x;
}

void Engraver::lay(const Score& score, const Heading& heading, Names names) {
    m_score = score;
    m_names = names;
    size_t staves = 0;
    for (const Part& p : score.parts) staves += p.staves.size();
    m_density = staves <= 3 ? 1 : staves <= 5 ? 1.2 : 1.4;
    while (!layPages(heading) && m_density < 6) m_density *= 1.12;
}

bool Engraver::layPages(const Heading& heading) {
    const Score& score = m_score;
    const double PAGE_W = pageWidth(), PAGE_H = pageHeight(), MARGIN = 8.5 * m_density, big = m_density;
    m_systems.clear();
    m_signs.clear();
    m_heads.clear();
    m_staves.clear();
    for (size_t p = 0; p < score.parts.size(); ++p)
        for (size_t s = 0; s < score.parts[p].staves.size(); ++s) m_staves.push_back({ int(p), int(s) });
    m_stops.clear();
    m_lows.clear();

    // Width of each bar, from the notes of all its staves
    struct Measure { std::vector<Column> columns; double width; };      // x from the start of the bar
    std::map<int, std::pair<double, bool>> sung;        // width of the words, and whether a hyphen follows
    for (const Word& w : score.words) sung[w.tick] = { wordWidth(w.text), w.goesOn };
    std::vector<Measure> measures;
    for (int b = 0; b < score.bars; ++b) {
        std::map<int, double> ticks;       // room before the note, for accidentals and for heads side by side
        for (size_t i = 0; i < m_staves.size(); ++i)
            for (const Voice& v : staffOf(i).bars[size_t(b)].voices)
                for (const Event& e : v.events) {
                    if (e.fullBar) continue;
                    double before = 0;
                    int accidentals = 0;
                    for (const Head& h : e.heads) accidentals += h.accidental != Accidental::None;
                    if (accidentals) before = 0.9 + 0.8 * (std::min(accidentals, 4) - 1);
                    ticks[e.tick] = std::max(ticks[e.tick], before);
                }
        Measure m;
        double x = 1.3;
        const int begin = b * score.barTicks(), end = begin + score.barTicks();
        if (ticks.empty()) { m.columns = { { begin, 1.3 }, { end, 9 } }; m.width = 9; measures.push_back(m); continue; }
        double wordsEnd = 0.2;          // words are centred under their notes, and never touch
        for (auto it = ticks.begin(); it != ticks.end(); ++it) {
            x += it->second;
            if (const auto w = sung.find(it->first); w != sung.end()) {
                x = std::max(x, wordsEnd + w->second.first / 2 - kHeadW / 2);
                wordsEnd = x + kHeadW / 2 + w->second.first / 2 + (w->second.second ? 1.1 : 0.6);
            }
            if (it == ticks.begin() && it->first > begin) m.columns.push_back({ begin, x }), x += roomFor(it->first - begin);
            m.columns.push_back({ it->first, x });
            const auto next = std::next(it);
            x += roomFor((next == ticks.end() ? end : next->first) - it->first);
        }
        x = std::max(x, wordsEnd - 0.2);
        m.columns.push_back({ end, x });
        m.width = x;
        measures.push_back(m);
    }

    // Room above and below each staff: high notes and low notes never meet the staff next to them
    const size_t staves = m_staves.size();
    const auto reach = [&](size_t i, int from, int to, bool above) {
        double most = 0;
        for (int b = from; b < to; ++b)
            for (const Voice& v : staffOf(i).bars[size_t(b)].voices)
                for (const Event& e : v.events)
                    for (const Head& h : e.heads) most = std::max(most, (h.marks ? 1.6 : 0) + (above ? (h.line - 8) * 0.5 + 1 + (h.line < 12 ? 2.8 : 0) : -h.line * 0.5 + 1 + (h.line > -4 ? 2.8 : 0)));
        return std::max(most, 0.0);
    };

    // The words are under the lowest notes of the line, and under its dynamics
    size_t singer = staves;
    for (size_t i = 0; i < staves; ++i) if (m_staves[i].part == score.singer && m_staves[i].staff == 0) singer = i;
    const auto wordsUnder = [&](size_t i, int from, int to) {
        const int a = from * score.barTicks(), b = to * score.barTicks();
        if (i != singer || std::none_of(score.words.begin(), score.words.end(), [&](const Word& w) { return w.tick < b && w.until >= a; })) return 0.0;
        double low = std::max(1.0, reach(i, from, to, false));
        for (int k = from; k < to; ++k) if (staffOf(i).bars[size_t(k)].dynamic) { low += 2.2; break; }
        if (std::any_of(staffOf(i).slurs.begin(), staffOf(i).slurs.end(), [&](const Slur& s) { return s.from < b && s.to >= a; })) low += 1.6;
        return 4 + low + 1.5;
    };
    const auto under = [&](size_t i, int from, int to) { return std::max(reach(i, from, to, false), wordsUnder(i, from, to) - 3); };

    // Lines of music, then pages
    const bool several = m_score.parts.size() > 1;
    const double names = several ? 9 : 0;
    double y = MARGIN + (heading.title.isEmpty() ? 3 : 9.5 * big + 4.5);
    int page = 0;
    bool fits = true;
    const auto newPage = [&] { m_signs.emplace_back(); m_heads.emplace_back(); };
    newPage();
    for (int b = 0; b < score.bars && staves;) {
        const bool first = b == 0;
        const double left = MARGIN + (first ? names : several ? 2 : 0), start = left + clefAndKeyWidth(first), right = PAGE_W - MARGIN;
        const double room = right - start;
        int to = b;
        double natural = 0;
        // Four bars to a line read best; more when they are nearly empty would only look crowded
        while (to < score.bars && to - b < 6 && (to == b || natural + measures[size_t(to)].width <= room)) natural += measures[size_t(to++)].width;
        if (to < score.bars && to - b == 5) { --to; natural -= measures[size_t(to)].width; }
        System sys;
        sys.left = left;
        sys.right = right;
        double stretch = room / natural;
        if (to == score.bars && stretch > 1.6 && to - b < 4) { stretch = 1.6; sys.right = start + natural * stretch; }
        double at = 0;
        for (size_t i = 0; i < staves; ++i) {
            if (i) at += 4 + std::max(m_staves[i].part == m_staves[i - 1].part ? 6.5 : staves > 3 ? 5.0 : 8.0, under(i - 1, b, to) + reach(i, b, to, true) + 1.5);
            sys.staves.push_back(at);
        }
        if (singer < staves) sys.words = wordsUnder(singer, b, to);
        // Names of the chords, then of the sections, over the highest notes
        const auto within = [&](const std::vector<Label>& l) { return std::any_of(l.begin(), l.end(), [&](const Label& x) { return x.tick >= b * score.barTicks() && x.tick < to * score.barTicks(); }); };
        const bool chords = within(score.chords), sections = within(score.sections);
        sys.chords = std::max(1.8, reach(0, b, to, true));
        sys.sections = (chords ? sys.chords + 2.6 : sys.chords) + 0.5;
        sys.tempo = sections ? sys.sections + 2.8 : chords ? sys.chords + 2.6 : 3.4;
        const double above = std::max({ 3.0, reach(0, b, to, true), chords ? sys.chords + 2 : 0, sections ? sys.sections + 2.2 : 0, first ? sys.tempo + 1 : 0 }), below = std::max(4.0, under(staves - 1, b, to) + 2);
        if (above + at + 4 + below > PAGE_H - 2 * MARGIN - (first ? 9.5 * big + 4.5 : 2)) fits = false;
        if (y + above + at + 4 + below > PAGE_H - MARGIN && !m_systems.empty() && m_systems.back().page == page) { ++page; newPage(); y = MARGIN + 2; }
        sys.page = page;
        sys.y = y + above;
        y = sys.y + at + 4 + below + 2;
        double x = start;
        for (int k = b; k < to; ++k) {
            BarBox box { k, x, measures[size_t(k)].width * stretch, measures[size_t(k)].columns };
            for (Column& c : box.columns) c.x = x + c.x * stretch;
            box.columns.back().x = x + box.w;
            x += box.w;
            sys.bars.push_back(box);
        }
        m_systems.push_back(sys);
        b = to;
    }
    m_pages = page + 1;
    if (!fits && m_density < 6) return false;

    // --- Signs ---
    const auto text = [&](int at, const QString& what, QPointF where, double size, int align, bool bold = false, bool italic = false) {
        if (what.isEmpty()) return;
        Sign s { Sign::Text };
        s.text = what;
        s.a = where;
        s.size = size;
        s.align = align;
        s.bold = bold;
        s.italic = italic;
        sign(at, s);
    };
    text(0, heading.title, { PAGE_W / 2, MARGIN + 4 * big }, 3.4 * big, 0, true);
    text(0, heading.subtitle, { PAGE_W / 2, MARGIN + 7.4 * big }, 1.9 * big, 0);
    text(0, heading.composer, { PAGE_W - MARGIN, MARGIN + 9.6 * big }, 1.7 * big, 1, false, true);
    if (m_pages > 1) for (int i = 0; i < m_pages; ++i) text(i, QString::number(i + 1), { PAGE_W / 2, PAGE_H - 4 * big }, 1.5 * big, 0);

    for (size_t n = 0; n < m_systems.size(); ++n) {
        const System& sys = m_systems[n];
        const double bottom = sys.bottom();
        if (n == 0) {
            const double ty = sys.y - sys.tempo;
            glyphAt(0, glyph::MetronomeQuarter, sys.left, ty, {}, -1, -1, 0.75);
            text(0, QStringLiteral("= %1").arg(QString::number(std::round(m_score.bpm * 10) / 10)) + (m_score.swing ? QStringLiteral("   Swing") : QString()), { sys.left + 1.7, ty + 0.2 }, 1.7, -1, true);
        } else {
            text(sys.page, QString::number(sys.bars.front().bar + 1), { sys.left, sys.y - 1.2 }, 1.3, -1, false, true);
        }
        for (const BarBox& box : sys.bars) {
            const auto here = [&](const Label& l) { return l.tick >= box.bar * m_score.barTicks() && l.tick < (box.bar + 1) * m_score.barTicks(); };
            for (const Label& l : m_score.chords) if (here(l)) text(sys.page, l.text, { columnX(box, l.tick), sys.y - sys.chords }, 2.1, -1, true);
            for (const Label& l : m_score.sections) if (here(l) && !l.text.isEmpty()) {
                text(sys.page, l.text, { l.tick == box.bar * m_score.barTicks() ? box.x + 0.5 : columnX(box, l.tick), sys.y - sys.sections }, 1.8, -1, true);
                m_signs[size_t(sys.page)].back().boxed = true;
            }
        }
        if (staves > 1) line(sys.page, { sys.left, sys.y - kStaffLine / 2 }, { sys.left, bottom + kStaffLine / 2 }, kBarLine);
        for (size_t i = 0; i < staves; ++i) {
            const Staff& staff = staffOf(i);
            const Part& part = m_score.parts[size_t(m_staves[i].part)];
            const double top = sys.y + sys.staves[i];
            for (int k = 0; k < 5; ++k) line(sys.page, { sys.left, top + k }, { sys.right, top + k }, kStaffLine);
            if (m_staves[i].staff == 0) {
                const double last = top + (part.staves.size() == 2 ? sys.staves[i + 1] - sys.staves[i] : 0) + 4;
                if (several && n == 0) text(sys.page, QFontMetricsF(QFont()).elidedText(part.name, Qt::ElideRight, 90), { sys.left - 1.8, (top + last) / 2 + 0.6 }, 1.7, 1);
                if (part.staves.size() == 2) {
                    Sign s { Sign::Glyph };
                    s.code = glyph::Brace;
                    s.a = { sys.left - 1.3, last };
                    s.b = { 1, (last - top) / 4 };          // a brace is as high as its staves
                    sign(sys.page, s);
                }
            }
            // Clef, key, time
            double x = sys.left + 0.7;
            const bool low = staff.clef == Clef::Bass || staff.clef == Clef::BassDown;
            const char32_t clef = staff.clef == Clef::Bass ? glyph::FClef : staff.clef == Clef::BassDown ? glyph::FClef8vb : staff.clef == Clef::TrebleUp ? glyph::GClef8va
                                : staff.clef == Clef::Percussion ? glyph::PercussionClef : glyph::GClef;
            glyphAt(sys.page, clef, x, staff.clef == Clef::Percussion ? top + 2 : low ? top + 1 : top + 3);
            x += 3.4;
            if (staff.clef != Clef::Percussion) {
                static const int sharps[7] = { 8, 5, 9, 6, 3, 7, 4 }, flats[7] = { 4, 7, 3, 6, 2, 5, 1 };
                for (int k = 0; k < std::abs(part.fifths); ++k) {
                    glyphAt(sys.page, part.fifths > 0 ? glyph::Sharp : glyph::Flat, x, lineY(top, (part.fifths > 0 ? sharps[k] : flats[k]) - (low ? 2 : 0)));
                    x += 1.0;
                }
            }
            if (n == 0)
                for (const auto& [value, dy] : { std::pair(m_score.meter.beats, 1.0), std::pair(m_score.meter.unit, 3.0) }) {
                    const double x0 = sys.left + clefAndKeyWidth(true) - (m_score.meter.beats > 9 ? 3.4 : 2.5);
                    if (value > 9) glyphAt(sys.page, char32_t(glyph::Time0 + value / 10), x0, top + dy);
                    glyphAt(sys.page, char32_t(glyph::Time0 + value % 10), x0 + (value > 9 ? 1.4 : m_score.meter.beats > 9 ? 0.9 : 0), top + dy);
                }
            m_staffNow = i;
            m_systemNow = n;
            for (const BarBox& box : sys.bars) drawBar(sys, box, i, staff, top);
            if (i == singer && sys.words > 0) drawWords(sys, top);
        }
        // Bar lines go through the staves of a part
        for (const BarBox& box : sys.bars)
            for (size_t i = 0; i < staves; ++i) {
                const bool joined = i + 1 < staves && m_staves[i + 1].part == m_staves[i].part;
                const double top = sys.y + sys.staves[i], end = joined ? sys.y + sys.staves[i + 1] : top + 4, x = box.x + box.w;
                if (box.bar + 1 == m_score.bars) {
                    line(sys.page, { x - 1.0, top }, { x - 1.0, end }, kBarLine);
                    line(sys.page, { x - 0.25, top - kStaffLine / 2 }, { x - 0.25, end + (joined ? 0 : kStaffLine / 2) }, 0.5);
                } else line(sys.page, { x, top }, { x, end }, kBarLine);
            }
    }
    for (size_t i = 0; i < staves; ++i) { drawSlurs(i); drawDynamics(i); }
    return true;
}

double Engraver::lowest(size_t staffIndex, size_t system, double from, double to) const {
    double low = m_systems[system].y + m_systems[system].staves[staffIndex] + 4;
    for (const Stop& s : m_stops) if (s.staff == staffIndex && s.system == system && s.x + s.width > from && s.x < to) low = std::max(low, s.bottom);
    for (const Low& l : m_lows) if (l.staff == staffIndex && l.system == system && l.to > from && l.from < to) low = std::max(low, l.y);
    return low;
}

// Notes in one breath, under one bow: on the side of the heads, over the stems when they do not all agree
void Engraver::drawSlurs(size_t staffIndex) {
    for (const Slur& slur : staffOf(staffIndex).slurs) {
        std::vector<const Stop*> stops;
        int stems = 0;
        for (const Stop& s : m_stops) if (s.staff == staffIndex && s.tick == slur.from && std::count(s.sources.begin(), s.sources.end(), slur.first)) stems = s.stems;
        for (const Stop& s : m_stops) if (s.staff == staffIndex && s.tick >= slur.from && s.tick <= slur.to && (!stems || !s.stems || s.stems == stems)) stops.push_back(&s);
        std::stable_sort(stops.begin(), stops.end(), [](const Stop* a, const Stop* b) { return a->tick < b->tick; });
        if (stops.size() < 2) continue;
        const bool above = stems ? stems > 0 : std::any_of(stops.begin(), stops.end(), [](const Stop* s) { return s->up < 0; });
        const double away = above ? -1 : 1;
        const auto edge = [&](const Stop* s) { return (above ? s->top : s->bottom) + away * 0.45; };
        const auto middle = [&](const Stop* s) { return s->x + s->width * (above && s->up > 0 ? 0.9 : !above && s->up < 0 ? 0.1 : 0.5); };
        for (size_t i = 0; i < stops.size();) {         // one piece for each line of music
            size_t j = i;
            while (j + 1 < stops.size() && stops[j + 1]->system == stops[i]->system) ++j;
            const System& sys = m_systems[stops[i]->system];
            const bool begins = i == 0, ends = j + 1 == stops.size();
            Sign s { Sign::Tie };
            s.a = { begins ? middle(stops[i]) : sys.bars.front().x + 0.2, edge(stops[i]) + (begins ? 0 : away * 0.5) };
            s.b = { ends ? middle(stops[j]) : sys.right - 0.3, edge(stops[j]) + (ends ? 0 : away * 0.5) };
            if (s.b.x() - s.a.x() < 1.2) s.b.setX(s.a.x() + 1.2);
            const double wide = s.b.x() - s.a.x();
            double high = std::clamp(0.6 + 0.055 * wide, 0.8, 2.4);
            for (size_t k = i; k <= j; ++k) {           // over every note between them
                const double t = (middle(stops[k]) - s.a.x()) / wide;
                if (t < 0.04 || t > 0.96) continue;
                const double level = s.a.y() + (s.b.y() - s.a.y()) * t;
                high = std::max(high, ((edge(stops[k]) - level) * away + 0.1) / std::max(0.5, 4 * t * (1 - t)));
            }
            s.size = away * std::min(high, 6.0);
            if (!above) m_lows.push_back({ staffIndex, stops[i]->system, s.a.x(), s.b.x(), std::max(s.a.y(), s.b.y()) + std::min(high, 6.0) });
            sign(sys.page, s);
            i = j + 1;
        }
    }
}

// How loud: letters under the first note of a bar, hairpins under the notes that swell or fade
void Engraver::drawDynamics(size_t staffIndex) {
    static const char32_t marks[] = { 0, 0xE52A, 0xE52B, 0xE520, 0xE52C, 0xE52D, 0xE522, 0xE52F, 0xE530 };
    const Staff& staff = staffOf(staffIndex);
    const int barTicks = m_score.barTicks();
    for (size_t n = 0; n < m_systems.size(); ++n) {
        const System& sys = m_systems[n];
        for (const BarBox& box : sys.bars) {
            const Bar& bar = staff.bars[size_t(box.bar)];
            if (!bar.dynamic) continue;
            for (const Voice& v : bar.voices) {
                const auto first = std::find_if(v.events.begin(), v.events.end(), [](const Event& e) { return !e.rest(); });
                if (first == v.events.end()) continue;
                const double x = columnX(box, first->tick) - 0.2;
                glyphAt(sys.page, marks[bar.dynamic], x, lowest(staffIndex, n, box.x, box.x + box.w) + 2.1);
                break;
            }
        }
        const int start = sys.bars.front().bar * barTicks, end = (sys.bars.back().bar + 1) * barTicks;
        for (const Swell& w : staff.swells) {
            if (w.from >= end || w.to <= start) continue;
            const auto xOf = [&](int tick) { for (const BarBox& b : sys.bars) if (tick < (b.bar + 1) * barTicks) return columnX(b, tick); return sys.right; };
            const Bar& bar = staff.bars[size_t(w.from / barTicks)];
            const bool arrives = w.to < int(staff.bars.size()) * barTicks && w.to % barTicks == 0 && staff.bars[size_t(w.to / barTicks)].dynamic;      // on a letter
            const bool letter = bar.dynamic && w.from >= start && w.from - w.from / barTicks * barTicks < PPQ;
            const double a = w.from < start ? sys.bars.front().x : xOf(w.from) + (letter ? 2.6 : 0), b = w.to >= end ? sys.right - 0.4 : xOf(w.to) + (arrives ? -0.8 : kHeadW);
            if (b - a < 1.5) continue;
            const double y = lowest(staffIndex, n, w.from < start ? a : xOf(w.from), b) + 1.55;
            const auto open = [&](double x) {           // half of its opening there
                const double t = (x - a) / (b - a), from = w.from < start ? 0.3 : 0.0, to = w.to >= end ? 0.45 : 0.62;
                return w.louder ? from + (to - from) * t : (w.to >= end ? 0.3 : 0.0) * t + (w.from < start ? 0.45 : 0.62) * (1 - t);
            };
            for (const double side : { -1.0, 1.0 }) line(sys.page, { a, y + side * open(a) }, { b, y + side * open(b) }, 0.14);
        }
    }
}

// The words under the notes: hyphens inside a word, and a line under the notes that hold its last syllable
void Engraver::drawWords(const System& sys, double top) {
    const int from = sys.bars.front().bar * m_score.barTicks(), to = (sys.bars.back().bar + 1) * m_score.barTicks();
    const double y = top + sys.words;
    const auto xOf = [&](int tick) {
        for (const BarBox& b : sys.bars) if (tick < (b.bar + 1) * m_score.barTicks()) return columnX(b, tick) + kHeadW / 2;
        return sys.right;
    };
    for (size_t i = 0; i < m_score.words.size(); ++i) {
        const Word& w = m_score.words[i];
        const Word* next = i + 1 < m_score.words.size() ? &m_score.words[i + 1] : nullptr;
        if (w.tick >= to || w.until < from) continue;
        double end = xOf(from) - kHeadW;            // where the word stops; the beginning of the line when it comes from the one before
        if (w.tick >= from) {
            Sign s { Sign::Text };
            s.text = w.text;
            s.a = { xOf(w.tick), y };
            s.size = kWords;
            s.from = w.tick;
            s.to = next ? next->tick : w.until + PPQ;
            sign(sys.page, s);
            end = s.a.x() + wordWidth(w.text) / 2;
        }
        if (w.goesOn && next) {
            const double stop = next->tick < to ? xOf(next->tick) - wordWidth(next->text) / 2 : sys.right;
            const double middle = next->tick < to ? (end + stop) / 2 : std::min(end + 0.6, sys.right);
            line(sys.page, { middle - 0.3, y - 0.45 }, { middle + 0.3, y - 0.45 }, 0.14);
        } else if (w.until > w.tick) {
            const double stop = w.until < to ? xOf(w.until) + kHeadW / 2 : sys.right - 0.5;
            if (stop > end + 0.8) line(sys.page, { end + 0.25, y }, { stop, y }, 0.13);
        }
    }
}

void Engraver::drawBar(const System& sys, const BarBox& box, size_t, const Staff& staff, double top) {
    const Bar& bar = staff.bars[size_t(box.bar)];
    const bool two = !bar.voices[1].events.empty();
    for (const Voice& v : bar.voices) drawVoice(sys, box, staff, v, two, top);
}

void Engraver::drawVoice(const System& sys, const BarBox& box, const Staff& staff, const Voice& voice, bool two, double top) {
    struct Chord { const Event* e; double x; int up; double tip; };     // tip: end of the stem
    const Part& part = m_score.parts[size_t(m_staves[m_staffNow].part)];
    const auto stemOf = [&](const Event& e) {
        if (voice.stems) return voice.stems;
        const int low = e.heads.front().line, high = e.heads.back().line;
        return high - 4 > 4 - low ? -1 : low == 4 && high == 4 ? -1 : high - 4 == 4 - low ? -1 : 1;
    };
    std::vector<Chord> chords;
    for (const Event& e : voice.events) {
        if (e.fullBar) {
            if (!two) glyphAt(sys.page, glyph::RestWhole, box.x + box.w / 2 - 0.56, top + 1);
            continue;
        }
        const double x = columnX(box, e.tick);
        if (e.rest()) {
            static const std::map<int, char32_t> signs = { { 2, glyph::RestHalf }, { 4, glyph::RestQuarter }, { 8, glyph::Rest8 }, { 16, glyph::Rest16 }, { 32, glyph::Rest32 }, { 1, glyph::RestWhole } };
            glyphAt(sys.page, signs.at(e.value.base), x, top + 2 - (two ? voice.stems * 2 : 0) - (e.value.base == 1 ? 1 : 0));
            if (e.value.dots) glyphAt(sys.page, glyph::Dot, x + 1.5, top + 1.5);
            continue;
        }
        chords.push_back({ &e, x, stemOf(e), 0 });
    }
    // One direction for all the notes of a beam
    for (size_t i = 0; i < chords.size();) {
        size_t j = i + 1;
        while (j < chords.size() && chords[i].e->beam >= 0 && chords[j].e->beam == chords[i].e->beam) ++j;
        if (j - i > 1 && !voice.stems) {
            int far = 0, up = -1;
            for (size_t k = i; k < j; ++k) for (const Head& h : chords[k].e->heads) if (std::abs(h.line - 4) > far) { far = std::abs(h.line - 4); up = h.line < 4 ? 1 : -1; }
            for (size_t k = i; k < j; ++k) chords[k].up = up;
        }
        i = j;
    }

    std::vector<Sign> names;        // over the heads
    for (Chord& c : chords) {
        const Event& e = *c.e;
        const double w = headWidth(e.value);
        const int end = e.end();
        // Heads a step apart go on both sides of the stem
        std::vector<double> dx(e.heads.size(), 0);
        if (c.up > 0) { for (size_t k = 1; k < e.heads.size(); ++k) if (e.heads[k].line - e.heads[k - 1].line <= 1 && dx[k - 1] == 0) dx[k] = w - 0.06; }
        else for (size_t k = e.heads.size(); k-- > 1;) if (e.heads[k].line - e.heads[k - 1].line <= 1 && dx[k] == 0) dx[k - 1] = -w + 0.06;
        const double leftmost = std::min(0.0, *std::min_element(dx.begin(), dx.end())), rightmost = std::max(0.0, *std::max_element(dx.begin(), dx.end()));
        std::vector<int> stacks;    // accidentals: the last line used in each column
        for (size_t k = e.heads.size(); k-- > 0;) {
            const Head& h = e.heads[k];
            const double y = lineY(top, h.line), x = c.x + dx[k];
            const char32_t code = h.cross && e.value.base > 2 ? glyph::CrossHead : e.value.base == 1 ? glyph::WholeHead : e.value.base == 2 ? glyph::HalfHead : glyph::BlackHead;
            glyphAt(sys.page, code, x, y, h.source, e.tick, end);
            m_heads[size_t(sys.page)].push_back({ QRectF(x, y - 0.5, w, 1), h, e.tick, e.value.ticks() });
            if (m_names != Names::None && staff.clef != Clef::Percussion && !h.cross) {
                static const char* const letters[7] = { "C", "D", "E", "F", "G", "A", "B" };
                static const char* const syllables[7] = { "Do", "Ré", "Mi", "Fa", "Sol", "La", "Si" };
                const int name = ((spell(h.key + part.written, part.fifths).diatonic % 7) + 7) % 7;
                Sign s { Sign::Text };
                s.text = QString::fromUtf8(m_names == Names::Letters ? letters[name] : syllables[name]);
                s.size = m_names == Names::Letters ? 1.0 : 0.72;
                s.a = { x + w / 2, y + s.size * 0.34 };
                s.bold = true;
                s.light = e.value.base > 2;
                names.push_back(s);
            }
            // It slides from the note before
            if (h.slide && !h.tieIn) {
                const Chord* before = &c == chords.data() ? nullptr : &c - 1;
                const Head* from = nullptr;
                if (before && before->e->end() == e.tick) for (const Head& o : before->e->heads) if (!from || std::abs(o.key - h.key) < std::abs(from->key - h.key)) from = &o;
                const double x0 = from ? before->x + headWidth(before->e->value) + (before->e->value.dots ? 0.9 : 0.25) : x - 2.2, y0 = from ? lineY(top, from->line) : y + 1;
                const double x1 = x + leftmost - (h.accidental != Accidental::None ? 1.5 : 0.25);
                if (x1 - x0 > 0.6) line(sys.page, { x0, y0 + (y - y0) * 0.08 }, { x1, y - (y - y0) * 0.08 }, 0.14);
            }
            for (int l = -2; l >= h.line; l -= 2) line(sys.page, { c.x + leftmost - 0.4, lineY(top, l) }, { c.x + rightmost + w + 0.4, lineY(top, l) }, kLedger);
            for (int l = 10; l <= h.line; l += 2) line(sys.page, { c.x + leftmost - 0.4, lineY(top, l) }, { c.x + rightmost + w + 0.4, lineY(top, l) }, kLedger);
            if (const char32_t a = accidentalSign(h.accidental)) {
                size_t column = 0;
                while (column < stacks.size() && stacks[column] - h.line < 6) ++column;
                if (column == stacks.size()) stacks.push_back(h.line); else stacks[column] = h.line;
                glyphAt(sys.page, a, c.x + leftmost - 1.25 - double(column) * 1.05, y, h.source, e.tick, end);
            }
            if (e.value.dots) glyphAt(sys.page, glyph::Dot, c.x + rightmost + w + 0.45, h.line % 2 ? y : y - 0.5, h.source, e.tick, end);
            // Ties: to the next head, or out of the line of music
            const double under = c.up > 0 ? 1 : -1;
            const int side = e.heads.size() > 1 ? (k + 1 > e.heads.size() / 2 && e.heads.size() - k <= e.heads.size() / 2 ? -1 : 1) : int(under);
            if (h.tieOut) {
                double to = sys.right;
                for (const BarBox& b : sys.bars) if (end >= b.bar * m_score.barTicks() && end < (b.bar + 1) * m_score.barTicks()) to = columnX(b, end) - 0.15;
                Sign s { Sign::Tie };
                s.a = { x + w + (e.value.dots ? 0.9 : 0.12), y + side * 0.35 };
                s.b = { std::max(to, s.a.x() + 1), y + side * 0.35 };
                s.size = side * std::min(1.1, 0.45 + 0.06 * (s.b.x() - s.a.x()));
                sign(sys.page, s);
            }
            if (h.tieIn && box.bar == sys.bars.front().bar && e.tick == box.bar * m_score.barTicks()) {
                Sign s { Sign::Tie };
                s.a = { x - 1.9, y + side * 0.35 };
                s.b = { x - 0.15, y + side * 0.35 };
                s.size = side * 0.5;
                sign(sys.page, s);
            }
        }
        // Stems reach the middle line at least
        const double high = lineY(top, e.heads.back().line), low = lineY(top, e.heads.front().line);
        const double extra = e.value.base == 32 ? 0.75 : 0;
        c.tip = c.up > 0 ? std::min(high - 3.5 - extra, top + 2) : std::max(low + 3.5 + extra, top + 2);
    }

    const auto stem = [&](const Chord& c, double tip) {
        const Event& e = *c.e;
        if (e.value.base == 1) return;
        const double x = c.up > 0 ? c.x + kHeadW - kStem / 2 : c.x + kStem / 2;
        const double from = lineY(top, c.up > 0 ? e.heads.front().line : e.heads.back().line) + (e.heads.front().cross ? 0 : c.up > 0 ? -0.17 : 0.17);
        line(sys.page, { x, from }, { x, tip }, kStem);
        int roll = 1;
        for (const Head& h : e.heads) roll = std::max(roll, h.roll);
        if (roll > 1 && !e.heads.front().tieIn) glyphAt(sys.page, char32_t(glyph::Tremolo1 + (roll <= 2 ? 0 : roll <= 4 ? 1 : 2)), x, tip + (c.up > 0 ? 1.6 : -1.6));
    };
    for (size_t i = 0; i < chords.size();) {
        size_t j = i + 1;
        while (j < chords.size() && chords[i].e->beam >= 0 && chords[j].e->beam == chords[i].e->beam) ++j;
        const int up = chords[i].up;
        if (j - i < 2) {
            stem(chords[i], chords[i].tip);
            const int base = chords[i].e->value.base;
            if (base >= 8) {
                const char32_t flag = base == 8 ? (up > 0 ? glyph::Flag8Up : glyph::Flag8Down) : base == 16 ? (up > 0 ? glyph::Flag16Up : glyph::Flag16Down) : up > 0 ? glyph::Flag32Up : glyph::Flag32Down;
                glyphAt(sys.page, flag, up > 0 ? chords[i].x + kHeadW - kStem : chords[i].x, chords[i].tip);
            }
            i = j;
            continue;
        }
        // The beam follows the first and the last note, gently, and leaves every stem long enough
        const double x0 = chords[i].x, x1 = chords[j - 1].x;
        const auto edge = [&](const Chord& c) { return lineY(top, up > 0 ? c.e->heads.back().line : c.e->heads.front().line); };
        const double slope = std::clamp((edge(chords[j - 1]) - edge(chords[i])) * 0.5, -1.0, 1.0) / std::max(1.0, x1 - x0);
        double y0 = chords[i].tip;
        int beams = 1;
        for (size_t k = i; k < j; ++k) beams = std::max(beams, chords[k].e->value.base == 32 ? 3 : chords[k].e->value.base == 16 ? 2 : 1);
        for (size_t k = i; k < j; ++k) {
            const double need = edge(chords[k]) - up * (2.6 + 0.6 * (beams - 1)) - slope * (chords[k].x - x0);
            y0 = up > 0 ? std::min(y0, need) : std::max(y0, need);
        }
        const auto yAt = [&](double x) { return y0 + slope * (x - x0); };
        const double shift = up > 0 ? kHeadW - kStem / 2 : kStem / 2;
        for (size_t k = i; k < j; ++k) { stem(chords[k], yAt(chords[k].x)); chords[k].tip = yAt(chords[k].x); }
        const auto beam = [&](double from, double to, int level) {
            Sign s { Sign::Beam };
            const double dy = up * (level * kBeamGap + kBeam / 2);
            s.a = { from + shift, yAt(from) + dy };
            s.b = { to + shift, yAt(to) + dy };
            s.size = kBeam;
            sign(sys.page, s);
        };
        beam(x0, x1, 0);
        for (int level = 1; level < beams; ++level)
            for (size_t k = i; k < j;) {
                const auto has = [&](size_t n) { return chords[n].e->value.base >= (level == 1 ? 16 : 32); };
                if (!has(k)) { ++k; continue; }
                size_t n = k;
                while (n + 1 < j && has(n + 1)) ++n;
                if (n > k) beam(chords[k].x, chords[n].x, level);
                else if (k > i) beam(chords[k].x - 1.1, chords[k].x, level);
                else beam(chords[k].x, chords[k].x + 1.1, level);
                k = n + 1;
            }
        i = j;
    }

    for (Sign& s : names) sign(sys.page, std::move(s));

    // Short, held, accented: on the side of the heads; over or under the stems when there are two voices
    for (const Chord& c : chords) {
        int marks = 0;
        for (const Head& h : c.e->heads) if (!h.tieIn) marks |= h.marks;
        const double upper = lineY(top, c.e->heads.back().line) - 0.5, lower = lineY(top, c.e->heads.front().line) + 0.5;
        Stop stop { m_staffNow, m_systemNow, c.e->tick, c.x, headWidth(c.e->value), upper, lower, c.up, voice.stems, c.e->heads.front().tieIn, {} };
        if (c.e->value.base > 1) (c.up > 0 ? stop.top : stop.bottom) = c.tip;
        for (const Head& h : c.e->heads) stop.sources.push_back(h.source);
        const bool above = voice.stems ? voice.stems > 0 : c.up < 0;
        const bool onStem = above == (c.up > 0) && c.e->value.base > 1;
        const double away = above ? -1 : 1;
        double y = onStem ? c.tip + away * 0.9 : lineY(top, above ? c.e->heads.back().line : c.e->heads.front().line) + away * 1.1;
        const Source& source = c.e->heads.front().source;
        const auto put = [&](char32_t over, char32_t under, double width, double step, bool outside) {
            if (outside) y = above ? std::min(y, top - 0.7) : std::max(y, top + 4.7);
            else if (y > top - 0.3 && y < top + 4.3) y = top + std::floor(y - top) + 0.5;       // between two lines
            glyphAt(sys.page, above ? over : under, c.x + (kHeadW - width) / 2, y, source, c.e->tick, c.e->end());
            y += away * step;
        };
        if (marks & Note::Staccato) put(glyph::StaccatoAbove, glyph::StaccatoBelow, 0.34, 0.8, false);
        if (marks & Note::Tenuto) put(glyph::TenutoAbove, glyph::TenutoBelow, 1.35, 0.8, false);
        if (marks & Note::Accent) put(glyph::AccentAbove, glyph::AccentBelow, 1.36, 1.2, true);
        if (marks & ~Note::Slur) (above ? stop.top : stop.bottom) = y - away * 0.3;
        m_stops.push_back(std::move(stop));
    }

    // Beats counted in three
    if (m_score.meter.unit != 4) return;
    for (int beat = box.bar * m_score.meter.beats; beat < (box.bar + 1) * m_score.meter.beats; ++beat) {
        const Event* first = nullptr;
        const Event* last = nullptr;
        bool beamed = true;
        for (const Event& e : voice.events) if (e.value.triplet && e.tick / PPQ == beat) { if (!first) first = &e; last = &e; beamed &= e.beam >= 0; }
        if (!first) continue;
        const double a = columnX(box, first->tick), b = columnX(box, last->tick) + kHeadW;
        double y = top - 1.2;
        int up = 1;
        for (const Chord& c : chords) if (c.e->tick / PPQ == beat) { up = c.up; break; }
        for (const Chord& c : chords)
            if (c.e->tick / PPQ == beat) y = up > 0 ? std::min(y, c.tip - 1.3) : std::max(std::max(y, top + 5.4), c.tip + 1.4);
        glyphAt(sys.page, glyph::Triplet3, (a + b) / 2 - 0.5, y + 0.7, {}, -1, -1, 0.85);
        if (!beamed || first == last) {
            const double hook = up > 0 ? 0.7 : -0.7, middle = (a + b) / 2;
            if (middle - a > 1.2) {
                line(sys.page, { a - 0.1, y }, { middle - 0.9, y }, 0.12);
                line(sys.page, { middle + 0.9, y }, { b + 0.1, y }, 0.12);
            }
            line(sys.page, { a - 0.1, y }, { a - 0.1, y + hook }, 0.12);
            line(sys.page, { b + 0.1, y }, { b + 0.1, y + hook }, 0.12);
        }
    }
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
void Engraver::paint(QPainter& p, int page, const std::set<Source>& selection, int playedTick, const Ink& ink) const {
    if (page < 0 || page >= m_pages) return;
    auto& font = MusicFont::get();
    p.setRenderHint(QPainter::Antialiasing);
    for (const Sign& s : m_signs[size_t(page)]) {
        const bool selected = s.source.index >= 0 && selection.count(s.source), played = playedTick >= 0 && s.from >= 0 && playedTick >= s.from && playedTick < s.to;
        const QColor c = s.light ? ink.paper : selected ? ink.selected : played ? ink.played : ink.ink;
        switch (s.kind) {
        case Sign::Glyph:
            p.save();
            p.translate(s.a);
            if (s.code == glyph::Brace) p.scale(std::min(3.0, 0.7 + s.b.y() * 0.6), s.b.y());
            else p.scale(s.size, s.size);
            p.fillPath(font.path(s.code), c);
            p.restore();
            break;
        case Sign::Line:
            p.setPen(QPen(c, s.size, Qt::SolidLine, Qt::FlatCap));
            p.drawLine(s.a, s.b);
            break;
        case Sign::Beam: {
            const double h = s.size / 2;
            QPainterPath shape;
            shape.moveTo(s.a.x() - kStem / 2, s.a.y() - h);
            shape.lineTo(s.b.x() + kStem / 2, s.b.y() - h);
            shape.lineTo(s.b.x() + kStem / 2, s.b.y() + h);
            shape.lineTo(s.a.x() - kStem / 2, s.a.y() + h);
            shape.closeSubpath();
            p.fillPath(shape, c);
            break;
        }
        case Sign::Tie: {
            const double third = (s.b.x() - s.a.x()) / 4, bulge = s.size * 1.35, thick = s.size > 0 ? 0.22 : -0.22;
            QPainterPath shape(s.a);
            shape.cubicTo({ s.a.x() + third, s.a.y() + bulge }, { s.b.x() - third, s.b.y() + bulge }, s.b);
            shape.cubicTo({ s.b.x() - third, s.b.y() + bulge - thick }, { s.a.x() + third, s.a.y() + bulge - thick }, s.a);
            p.fillPath(shape, c);
            p.setPen(QPen(c, 0.07));
            p.drawPath(shape);
            break;
        }
        case Sign::Text: {
            const QFont f = textFont(s.bold, s.italic);     // drawn as a shape too
            const double k = s.size / 100, w = QFontMetricsF(f).horizontalAdvance(s.text);
            QPainterPath shape;
            shape.addText(s.align < 0 ? 0 : s.align > 0 ? -w : -w / 2, 0, f, s.text);
            p.save();
            p.translate(s.a);
            p.scale(k, k);
            p.fillPath(shape, c);
            if (s.boxed) { p.setPen(QPen(c, 8)); p.setBrush(Qt::NoBrush); p.drawRect(shape.boundingRect().adjusted(-28, -24, 28, 24)); }
            p.restore();
            break;
        }
        }
    }
}

// ---------------------------------------------------------------------------
// Finding things
// ---------------------------------------------------------------------------
const Engraver::HeadBox* Engraver::headAt(int page, const QPointF& at) const {
    if (page < 0 || page >= m_pages) return nullptr;
    const HeadBox* best = nullptr;
    double nearest = 1e9;
    for (const HeadBox& h : m_heads[size_t(page)]) {
        if (!h.box.adjusted(-0.25, -0.12, 0.25, 0.12).contains(at)) continue;
        const QPointF d = at - h.box.center();
        if (const double far = std::hypot(d.x(), d.y()); far < nearest) { nearest = far; best = &h; }
    }
    return best;
}

std::vector<const Engraver::HeadBox*> Engraver::headsIn(int page, const QRectF& r) const {
    std::vector<const HeadBox*> out;
    if (page >= 0 && page < m_pages) for (const HeadBox& h : m_heads[size_t(page)]) if (r.intersects(h.box)) out.push_back(&h);
    return out;
}

Engraver::Place Engraver::placeAt(int page, const QPointF& at) const {
    Place out;
    double nearest = 9;     // staff spaces from the middle of a staff
    for (size_t n = 0; n < m_systems.size(); ++n) {
        const System& sys = m_systems[n];
        if (sys.page != page) continue;
        for (size_t i = 0; i < sys.staves.size(); ++i) {
            const double top = sys.y + sys.staves[i], far = std::abs(at.y() - top - 2);
            if (far >= nearest) continue;
            for (const BarBox& box : sys.bars) {
                if (at.x() < box.x || at.x() >= box.x + box.w) continue;
                nearest = far;
                out = { true, m_staves[i].part, m_staves[i].staff, box.bar, 0, int(std::lround((top + 4 - at.y()) * 2)), false, int(n) };
                const double x = at.x() - kHeadW / 2;
                const auto& c = box.columns;
                out.tick = c.front().tick;
                for (size_t k = 0; k + 1 < c.size(); ++k)
                    if (x >= c[k].x) out.tick = c[k].tick + (c[k + 1].tick - c[k].tick) * std::clamp((x - c[k].x) / std::max(0.01, c[k + 1].x - c[k].x), 0.0, 0.999);
                // On top of notes that are there: with them
                for (size_t k = 0; k + 1 < c.size(); ++k) if (std::abs(x - c[k].x) < 0.8) { out.tick = c[k].tick; out.onColumn = true; }
            }
        }
    }
    return out;
}

double Engraver::staffTop(int system, int part, int staff) const {
    const System& sys = m_systems[size_t(system)];
    for (size_t i = 0; i < m_staves.size(); ++i) if (m_staves[i].part == part && m_staves[i].staff == staff) return sys.y + sys.staves[i];
    return sys.y;
}

QPointF Engraver::pointOf(const Place& place) const {
    if (!place.valid || place.system >= int(m_systems.size())) return {};
    for (const BarBox& box : m_systems[size_t(place.system)].bars)
        if (box.bar == int(place.tick) / m_score.barTicks()) return { columnX(box, int(place.tick)) + kHeadW / 2, lineY(staffTop(place.system, place.part, place.staff), place.line) };
    return {};
}

Engraver::Spot Engraver::spotOf(double tick) const {
    for (const System& sys : m_systems)
        for (const BarBox& box : sys.bars)
            if (tick >= box.bar * m_score.barTicks() && tick < (box.bar + 1) * m_score.barTicks())
                return { sys.page, columnX(box, int(tick)) + kHeadW / 2, sys.y - 2, sys.bottom() + 2 };
    return {};
}

} // namespace halfstar::score

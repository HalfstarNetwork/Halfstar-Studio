// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "Sheet.h"
#include "core/Arranging.h"
#include "ui/Theme.h"

#include <QFontMetricsF>
#include <QPageSize>
#include <QPdfWriter>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace halfstar::lyrics {

// ---------------------------------------------------------------------------
// What is on it
// ---------------------------------------------------------------------------
QString chordIn(const QString& name, int semitones, bool flats) {
    static const char* const sharp[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* const flat[12] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    const auto moved = [&](const QString& part) {
        if (part.isEmpty()) return part;
        int pitch = int(QStringLiteral("C.D.EF.G.A.B").indexOf(part[0]));
        if (pitch < 0) return part;
        int used = 1;
        if (part.size() > 1 && part[1] == QLatin1Char('#')) { ++pitch; ++used; }
        else if (part.size() > 1 && part[1] == QLatin1Char('b')) { --pitch; ++used; }
        const int n = ((pitch + semitones) % 12 + 12) % 12;
        return QString::fromLatin1(flats ? flat[n] : sharp[n]) + part.mid(used);
    };
    const qsizetype slash = name.lastIndexOf(QLatin1Char('/'));
    // "C6/9" is not a chord over a 9
    if (slash > 0 && slash + 1 < name.size() && name[slash + 1].isUpper()) return moved(name.left(slash)) + QLatin1Char('/') + moved(name.mid(slash + 1));
    return moved(name);
}

// Keys that are written with flats: F, Bb, Eb, Ab, Db, and their minors
static bool writtenWithFlats(int root, ScaleType scale) {
    const int major = scale == ScaleType::Major || scale == ScaleType::None ? root : scale == ScaleType::Dorian ? root + 10 : scale == ScaleType::Phrygian ? root + 8 : root + 3;
    static const bool flats[12] = { false, true, false, true, false, true, false, false, true, false, true, false };
    return flats[(major % 12 + 12) % 12];
}

Sheet makeSheet(const Project& p, const SheetOptions& options) {
    Sheet s;
    s.title = p.title;
    s.artist = options.artist;
    s.bpm = p.bpm;
    s.capo = options.chords ? std::clamp(options.capo, 0, 11) : 0;
    const bool flats = writtenWithFlats((p.scaleRoot - s.capo + 12) % 12, p.scale);
    if (p.scale != ScaleType::None) s.key = chordIn(QStringLiteral("C"), p.scaleRoot, writtenWithFlats(p.scaleRoot, p.scale)) + (p.scale == ScaleType::Major ? QString() : QStringLiteral("m"));
    const auto spans = options.chords ? arranging::songChords(p) : std::vector<noteedits::ChordSpan>();
    // From one place to another: the one that is heard first, then those that come
    struct Change { int tick; QString name; };
    const auto changes = [&](int from, int to) {
        std::vector<Change> out;
        for (const auto& c : spans) {
            if (c.end <= from || c.start >= to) continue;
            const QString name = chordIn(c.name, -s.capo, flats);
            if (out.empty() || out.back().name != name) out.push_back({ std::max(from, c.start), name });
        }
        return out;
    };
    const Language language = languageOf(p);
    std::vector<int> times;
    for (const LyricLine& l : p.lyrics) if (l.tick >= 0) times.push_back(l.tick);
    std::sort(times.begin(), times.end());
    const int bar = p.meter.barTicks();
    for (size_t i = 0; i < p.lyrics.size(); ++i) {
        const LyricLine& l = p.lyrics[i];
        SheetLine out;
        out.heading = isHeading(l.text);
        out.text = out.heading ? headingName(l.text) : l.text.trimmed();
        if (out.heading) {
            // A part that nobody sings: its chords, bar by bar
            size_t next = i + 1;
            while (next < p.lyrics.size() && p.lyrics[next].text.trimmed().isEmpty()) ++next;
            const int section = next == p.lyrics.size() || isHeading(p.lyrics[next].text) ? sectionOf(p, int(i)) : -1;
            if (section >= 0 && !spans.empty()) {
                const auto range = arranging::sectionAt(p, p.markers[size_t(section)].tick);
                QString last;
                for (int at = range.start; at < range.end && out.bars.size() < 400; at += bar) {
                    QStringList names;
                    for (const Change& c : changes(at, std::min(at + bar, range.end))) names << c.name;
                    if (names.isEmpty() && !last.isEmpty()) names << last;
                    out.bars += QStringLiteral("| ") + (names.isEmpty() ? QStringLiteral("–") : names.join(QStringLiteral("  "))) + QLatin1Char(' ');
                    if (!names.isEmpty()) last = names.back();
                }
                if (last.isEmpty()) out.bars.clear(); else out.bars += QLatin1Char('|');
            }
        } else if (l.sung() && !spans.empty()) {
            const auto after = std::upper_bound(times.begin(), times.end(), l.tick);
            int end = after == times.end() ? l.tick + 2 * bar : std::min(*after, l.tick + 8 * bar);
            for (const Marker& m : p.markers) if (m.tick > l.tick) { end = std::min(end, m.tick); break; }       // what follows the part is not under its last line
            // Where each syllable begins in the text
            std::vector<int> at;
            int from = 0;
            for (const Syllable& x : cut(out.text, language)) {
                const int found = int(out.text.indexOf(x.text, from));
                at.push_back(found < 0 ? from : found);
                from = at.back() + int(x.text.size());
            }
            for (const Change& c : changes(l.tick, end)) {
                const int k = int(std::lround(double(c.tick - l.tick) / std::max(1, end - l.tick) * double(at.size())));
                const int place = k < int(at.size()) ? at[size_t(k)] : int(out.text.size()) + 1;
                if (!out.chords.empty() && out.chords.back().at >= place) out.chords.push_back({ out.chords.back().at + 1, c.name });
                else out.chords.push_back({ place, c.name });
            }
        }
        s.lines.push_back(std::move(out));
    }
    return s;
}

// ---------------------------------------------------------------------------
// ChordPro
// ---------------------------------------------------------------------------
QString toChordPro(const Sheet& s) {
    QString out = QStringLiteral("{title: %1}\n").arg(s.title);
    if (!s.artist.isEmpty()) out += QStringLiteral("{artist: %1}\n").arg(s.artist);
    if (!s.key.isEmpty()) out += QStringLiteral("{key: %1}\n").arg(s.key);
    if (s.bpm > 0) out += QStringLiteral("{tempo: %1}\n").arg(std::lround(s.bpm));
    if (s.capo) out += QStringLiteral("{capo: %1}\n").arg(s.capo);
    out += QLatin1Char('\n');
    QString open;       // the part that is not finished
    const auto close = [&] {
        while (out.endsWith(QStringLiteral("\n\n"))) out.chop(1);
        if (!open.isEmpty()) out += QStringLiteral("{end_of_%1}\n").arg(open);
        open.clear();
        if (!out.endsWith(QStringLiteral("\n\n"))) out += QLatin1Char('\n');
    };
    for (const SheetLine& l : s.lines) {
        if (l.heading) {
            close();
            const QString name = l.text.toLower();
            const bool chorus = name.startsWith(QStringLiteral("chorus")) || name.startsWith(QStringLiteral("refrain")) || name.startsWith(QStringLiteral("hook"));
            if (!l.bars.isEmpty()) out += QStringLiteral("{comment: %1  %2}\n").arg(l.text, l.bars);
            else { open = chorus ? QStringLiteral("chorus") : name.startsWith(QStringLiteral("bridge")) || name.startsWith(QStringLiteral("pont")) ? QStringLiteral("bridge") : QStringLiteral("verse"); out += QStringLiteral("{start_of_%1: %2}\n").arg(open, l.text); }
            continue;
        }
        QString text = l.text;
        for (size_t i = l.chords.size(); i-- > 0;) {
            const auto& c = l.chords[i];
            if (c.at > text.size()) text = text.leftJustified(c.at, QLatin1Char(' '));
            text.insert(c.at, QLatin1Char('[') + c.name + QLatin1Char(']'));
        }
        out += text + QLatin1Char('\n');
    }
    close();
    return out.trimmed() + QLatin1Char('\n');
}

QString fromChordPro(const QString& file) {
    static const QRegularExpression directive(QStringLiteral("^\\s*\\{\\s*([a-z_]+)\\s*(?::\\s*(.*?))?\\s*\\}\\s*$"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression chord(QStringLiteral("\\[[^\\]]*\\]"));
    static const QHash<QString, QString> parts { { "start_of_chorus", "Chorus" }, { "soc", "Chorus" }, { "start_of_verse", "Verse" }, { "sov", "Verse" }, { "start_of_bridge", "Bridge" }, { "sob", "Bridge" } };
    QStringList out;
    bool tab = false;       // drawings of the strings of a guitar are not words
    for (const QString& line : file.split(QLatin1Char('\n'))) {
        if (line.startsWith(QLatin1Char('#'))) continue;
        if (const auto m = directive.match(line); m.hasMatch()) {
            const QString what = m.captured(1).toLower(), text = m.captured(2);
            if (what == QLatin1String("start_of_tab") || what == QLatin1String("sot")) tab = true;
            else if (what == QLatin1String("end_of_tab") || what == QLatin1String("eot")) tab = false;
            else if (parts.contains(what)) out << QLatin1Char('[') + (text.isEmpty() ? parts[what] : text) + QLatin1Char(']');
            else if (what == QLatin1String("chorus")) out << QStringLiteral("[Chorus]");
            else if ((what == QLatin1String("comment") || what == QLatin1String("c")) && !text.isEmpty()) out << QLatin1Char('[') + text.section(QLatin1Char('|'), 0, 0).trimmed() + QLatin1Char(']');
            continue;
        }
        if (tab) continue;
        QString words = line;
        words = words.remove(chord).simplified();
        if (words.isEmpty() && (out.isEmpty() || out.back().isEmpty() || !line.trimmed().isEmpty())) continue;
        out << words;
    }
    return out.join(QLatin1Char('\n')).trimmed();
}

// ---------------------------------------------------------------------------
// Pages
// ---------------------------------------------------------------------------
QFont SheetPages::font(Kind k) {
    QFont f = Theme::uiFont();
    f.setPixelSize(k == Kind::Title ? 24 : k == Kind::Dim ? 11 : k == Kind::Heading ? 12 : k == Kind::Chord ? 11 : 13);
    f.setWeight(k == Kind::Title ? QFont::Bold : k == Kind::Heading || k == Kind::Chord ? QFont::DemiBold : QFont::Normal);
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

void SheetPages::lay(const Sheet& s) {
    constexpr double margin = 54, gap = 30, textH = 18, chordH = 14, headingH = 20, spaceH = 11;
    const QFontMetricsF words(font(Kind::Text)), chords(font(Kind::Chord));
    // Rows: a line that is too long goes on under itself, with its own chords
    struct Row { double height = 0, width = 0; std::vector<Item> items; bool heading = false, space = false; };
    const auto rowsFor = [&](double most) {
        std::vector<Row> rows;
        for (const SheetLine& l : s.lines) {
            if (l.heading) {
                Row r;
                r.heading = true;
                r.height = headingH;
                r.items.push_back({ 0, 14, l.text.toUpper(), Kind::Heading });
                rows.push_back(r);
                QString left = l.bars;
                while (!left.isEmpty()) {       // cut between two bars
                    qsizetype end = left.size();
                    while (chords.horizontalAdvance(left.left(end)) > most) { const qsizetype bar = left.lastIndexOf(QStringLiteral(" | "), end - 4); if (bar <= 0) break; end = bar + 2; }
                    Row b;
                    b.height = textH;
                    b.items.push_back({ 0, 13, left.left(end), Kind::Chord });
                    b.width = chords.horizontalAdvance(left.left(end));
                    rows.push_back(b);
                    left = end >= left.size() ? QString() : left.mid(end - 1);
                }
                continue;
            }
            if (l.text.isEmpty()) { Row r; r.space = true; r.height = spaceH; rows.push_back(r); continue; }
            int from = 0;
            while (from < l.text.size()) {
                int to = int(l.text.size());
                while (words.horizontalAdvance(l.text.mid(from, to - from)) > most) {
                    const int space = int(l.text.lastIndexOf(QLatin1Char(' '), to - 1));
                    if (space <= from) { to = std::max(from + 1, to - 1); continue; }       // one endless word
                    to = space;
                }
                Row r;
                const bool last = to >= l.text.size();
                double end = -100;
                for (const auto& c : l.chords) {
                    if (c.at < from || (c.at >= to && !last)) continue;
                    const double x = std::max(words.horizontalAdvance(l.text.mid(from, std::min(c.at, to) - from)) + (c.at > to ? 8 : 0), end + 6);
                    r.items.push_back({ x, 11, c.name, Kind::Chord });
                    end = x + chords.horizontalAdvance(c.name);
                }
                const bool played = !r.items.empty();
                r.items.push_back({ 0, played ? chordH + 13 : 13, l.text.mid(from, to - from), Kind::Text });
                r.height = textH + (played ? chordH : 0);
                r.width = std::max(end, words.horizontalAdvance(l.text.mid(from, to - from)));
                rows.push_back(r);
                from = to;
                while (from < l.text.size() && l.text[from] == QLatin1Char(' ')) ++from;
            }
        }
        while (!rows.empty() && rows.back().space) rows.pop_back();
        return rows;
    };

    QStringList about;
    if (!s.artist.isEmpty()) about << s.artist;
    if (!s.key.isEmpty()) about << QStringLiteral("Key of %1").arg(s.key);
    if (s.bpm > 0) about << QStringLiteral("%1 BPM").arg(std::lround(s.bpm));
    if (s.capo) about << QStringLiteral("Capo %1").arg(s.capo);
    const double top = margin + 58;
    // Two columns when the lines are short and one page is not enough
    std::vector<Row> rows = rowsFor(W - 2 * margin);
    const double column = (W - 2 * margin - gap) / 2;
    double height = 0, widest = 0;
    for (const Row& r : rows) { height += r.height; widest = std::max(widest, r.width); }
    m_columns = height > H - margin - top && widest <= column ? 2 : 1;

    m_pages.assign(1, {});
    m_pages[0].push_back({ margin, margin + 20, QFontMetricsF(font(Kind::Title)).elidedText(s.title, Qt::ElideRight, W - 2 * margin), Kind::Title });
    m_pages[0].push_back({ margin, margin + 38, about.join(QStringLiteral("   ·   ")), Kind::Dim });
    double y = top;
    int at = 0;         // column
    for (size_t i = 0; i < rows.size(); ++i) {
        const Row& r = rows[i];
        const double begin = m_pages.size() == 1 ? top : margin;
        // A heading is never alone at the bottom
        const double need = r.height + (r.heading && i + 1 < rows.size() ? rows[i + 1].height : 0);
        if (y + need > H - margin && y > begin) {
            if (++at >= m_columns) { at = 0; m_pages.emplace_back(); }
            y = m_pages.size() == 1 ? top : margin;
            if (r.space) continue;
        }
        for (Item item : r.items) {
            item.x += margin + at * (column + gap);
            item.y += y;
            m_pages.back().push_back(std::move(item));
        }
        y += r.height;
    }
    if (m_pages.size() > 1)
        for (size_t i = 0; i < m_pages.size(); ++i) m_pages[i].push_back({ W - margin - 20, H - 26, QStringLiteral("%1 / %2").arg(i + 1).arg(m_pages.size()), Kind::Dim });
}

void SheetPages::paint(QPainter& p, int page, const Ink& ink) const {
    if (page < 0 || page >= count()) return;
    for (const Item& i : m_pages[size_t(page)]) {
        p.setFont(font(i.kind));
        p.setPen(i.kind == Kind::Chord ? ink.chord : i.kind == Kind::Dim || i.kind == Kind::Heading ? ink.dim : ink.text);
        p.drawText(QPointF(i.x, i.y), i.text);
    }
}

bool SheetPages::writePdf(const QString& path, const QString& title) const {
    QPdfWriter pdf(path);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setPageMargins(QMarginsF(0, 0, 0, 0));
    pdf.setResolution(300);
    pdf.setTitle(title);
    pdf.setCreator(QStringLiteral("Halfstar Studio"));
    QPainter p;
    if (!p.begin(&pdf)) return false;
    for (int i = 0; i < count(); ++i) {
        if (i) pdf.newPage();
        p.save();
        p.scale(pdf.width() / W, pdf.width() / W);
        paint(p, i, {});
        p.restore();
    }
    return p.end();
}

} // namespace halfstar::lyrics

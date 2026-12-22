// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "Words.h"
#include "core/Arranging.h"

#include <QMap>
#include <QRegularExpression>
#include <QSettings>
#include <algorithm>
#include <cmath>

namespace halfstar::lyrics {

bool isHeading(const QString& line) { return LyricLine { 0, -1, line }.heading(); }

QString headingName(const QString& line) { return isHeading(line) ? line.trimmed().mid(1).chopped(1).trimmed() : QString(); }

Language languageOf(const Project& p) {
    const QString chosen = QSettings().value(QStringLiteral("lyrics/language")).toString();
    return chosen == QLatin1String("English") ? Language::English : chosen == QLatin1String("French") ? Language::French : chosen == QLatin1String("Other") ? Language::Other : guessLanguage(text(p));
}

std::vector<Syllable> cut(const QString& line, Language l) {
    std::vector<Syllable> out;
    static const QRegularExpression spaces(QStringLiteral("\\s+"));
    for (const QString& token : line.split(spaces, Qt::SkipEmptyParts)) {
        // The signs around a word stay with it; "rendez-vous" is two words that hold together
        const QStringList words = token.split(QLatin1Char('-'), Qt::SkipEmptyParts);
        for (int i = 0; i < words.size(); ++i) {
            const QString& w = words[i];
            int a = 0, b = int(w.size());
            while (a < b && !w[a].isLetterOrNumber()) ++a;
            while (b > a && !w[b - 1].isLetterOrNumber()) --b;
            if (a == b) { if (!out.empty()) out.back().text += QLatin1Char(' ') + w; continue; }      // a sign alone: "wait !"
            QStringList pieces = Speech::get().split(w.mid(a, b - a), l);
            pieces.front().prepend(w.left(a));
            pieces.back().append(w.mid(b));
            for (int k = 0; k < pieces.size(); ++k) out.push_back({ pieces[k], k + 1 < pieces.size() || i + 1 < words.size() });
        }
    }
    return out;
}

QString text(const Project& p) {
    QStringList l;
    for (const auto& line : p.lyrics) l << line.text;
    return l.join(QLatin1Char('\n'));
}

// ---------------------------------------------------------------------------
// Writing
// ---------------------------------------------------------------------------
void setText(Project& p, const QString& text) {
    QStringList now = text.split(QLatin1Char('\n'));
    if (now.size() == 1 && now.front().isEmpty()) now.clear();
    std::vector<LyricLine>& was = p.lyrics;
    const int n = int(was.size()), m = int(now.size());
    // What was not touched, at both ends
    int head = 0, tail = 0;
    while (head < n && head < m && was[size_t(head)].text == now[head]) ++head;
    while (tail < n - head && tail < m - head && was[size_t(n - 1 - tail)].text == now[m - 1 - tail]) ++tail;
    const int a = n - head - tail, b = m - head - tail;
    // In between, the longest list of lines that are in both (when a verse was moved or pasted)
    std::vector<int> from(size_t(b), -1);
    if (a > 0 && b > 0 && qint64(a) * b < 4'000'000) {
        std::vector<int> best(size_t(a + 1) * size_t(b + 1), 0);
        const auto at = [&](int i, int j) -> int& { return best[size_t(i) * size_t(b + 1) + size_t(j)]; };
        const auto same = [&](int i, int j) { return !now[head + j].isEmpty() && was[size_t(head + i)].text == now[head + j]; };
        for (int i = a - 1; i >= 0; --i) for (int j = b - 1; j >= 0; --j) at(i, j) = same(i, j) ? at(i + 1, j + 1) + 1 : std::max(at(i + 1, j), at(i, j + 1));
        for (int i = 0, j = 0; i < a && j < b;) {
            if (same(i, j)) from[size_t(j++)] = i++;
            else if (at(i + 1, j) >= at(i, j + 1)) ++i;
            else ++j;
        }
    }
    // The others were corrected: each new line takes the place of an old one, between those that are known
    for (int j = 0, next = 0; j < b; ++j) {
        if (from[size_t(j)] >= 0) { next = from[size_t(j)] + 1; continue; }
        int limit = a;
        for (int k = j; k < b; ++k) if (from[size_t(k)] >= 0) { limit = from[size_t(k)]; break; }
        if (next < limit) from[size_t(j)] = next++;
    }
    std::vector<LyricLine> lines;
    lines.reserve(size_t(m));
    for (int j = 0; j < m; ++j) {
        const int source = j < head ? j : j >= m - tail ? n - (m - j) : from[size_t(j - head)] < 0 ? -1 : head + from[size_t(j - head)];
        LyricLine l = source >= 0 ? was[size_t(source)] : LyricLine {};
        if (source < 0) l.id = p.newId();
        l.text = now[j];
        lines.push_back(std::move(l));
    }
    was = std::move(lines);
}

// ---------------------------------------------------------------------------
// Time
// ---------------------------------------------------------------------------
int lineAt(const std::vector<LyricLine>& lines, double tick) {
    int found = -1;
    for (int i = 0; i < int(lines.size()); ++i) {
        const int t = lines[size_t(i)].tick;
        if (t >= 0 && t <= tick && (found < 0 || t >= lines[size_t(found)].tick)) found = i;
    }
    return found;
}

int lineAfter(const std::vector<LyricLine>& lines, int line) {
    for (int i = std::max(0, line + 1); i < int(lines.size()); ++i) if (isSung(lines[size_t(i)])) return i;
    return -1;
}

void setTime(std::vector<LyricLine>& lines, int line, int tick) {
    if (line < 0 || line >= int(lines.size())) return;
    lines[size_t(line)].tick = std::max(0, tick);
    for (size_t i = size_t(line) + 1; i < lines.size(); ++i) if (lines[i].tick >= 0 && lines[i].tick <= tick) lines[i].tick = -1;
}

// "Verse 2", "Second verse" and "Couplet 2" are all verses
static QString partOf(const QString& name) {
    static const QMap<QString, QString> others {
        { "couplet", "verse" }, { "refrain", "chorus" }, { "hook", "chorus" }, { "pont", "bridge" }, { "pre-refrain", "pre-chorus" }, { "pré-refrain", "pre-chorus" },
        { "prechorus", "pre-chorus" }, { "strophe", "verse" }, { "estribillo", "chorus" }, { "verso", "verse" }, { "puente", "bridge" }
    };
    QString t = name.toLower().section(QLatin1Char(':'), 0, 0);
    static const QRegularExpression notLetters(QStringLiteral("[^\\p{L}\\- ]"));
    t = t.remove(notLetters).simplified();
    return others.value(t, t);
}

int sectionOf(const Project& p, int heading) {
    const QString name = headingName(p.lyrics[size_t(heading)].text), part = partOf(name);
    if (part.isEmpty()) return -1;
    // The same name, number included, or the same turn of the same part
    int found = -1, exact = 0, turn = 0;
    for (size_t m = 0; m < p.markers.size(); ++m) if (p.markers[m].name.compare(name, Qt::CaseInsensitive) == 0) { ++exact; found = int(m); }
    if (exact == 1) return found;
    for (int i = 0; i < heading; ++i) if (isHeading(p.lyrics[size_t(i)].text)) turn += partOf(headingName(p.lyrics[size_t(i)].text)) == part;
    for (size_t m = 0; m < p.markers.size(); ++m) if (partOf(p.markers[m].name) == part && turn-- == 0) return int(m);
    return -1;
}

int placeOnSections(Project& p) {
    const int bar = p.meter.barTicks();
    int placed = 0;
    for (size_t i = 0; i < p.lyrics.size(); ++i) {
        if (!isHeading(p.lyrics[i].text)) continue;
        const int section = sectionOf(p, int(i));
        std::vector<size_t> lines;
        bool timed = true;
        for (size_t j = i + 1; j < p.lyrics.size() && !isHeading(p.lyrics[j].text); ++j)
            if (isSung(p.lyrics[j])) { lines.push_back(j); timed &= p.lyrics[j].tick >= 0; }
        if (section < 0 || lines.empty() || timed) continue;
        const auto range = arranging::sectionAt(p, p.markers[size_t(section)].tick);
        const int length = range.end - range.start, n = int(lines.size());
        // Whole bars when there is room for them, then beats
        int step = 0;
        for (const int s : { 8 * bar, 4 * bar, 2 * bar, bar, bar / 2, p.meter.beatTicks() }) if (s * n <= length) { step = s; break; }
        if (!step) step = std::max(1, length / n);
        for (int j = 0; j < n; ++j) p.lyrics[lines[size_t(j)]].tick = range.start + j * step;
        placed += n;
    }
    return placed;
}

QString textFromSections(const Project& p) {
    QStringList out;
    for (const auto& m : p.markers) out << QLatin1Char('[') + m.name + QLatin1Char(']') << QString() << QString();
    if (!out.isEmpty()) out.removeLast();
    return out.join(QLatin1Char('\n'));
}

// ---------------------------------------------------------------------------
// Rhymes
// ---------------------------------------------------------------------------
std::vector<LineInfo> analyse(const std::vector<LyricLine>& lines, Language l) {
    const Speech& speech = Speech::get();
    std::vector<LineInfo> out(lines.size());
    QStringList endings;
    for (size_t i = 0; i < lines.size(); ++i) {
        out[i].heading = isHeading(lines[i].text);
        if (!out[i].heading) out[i].syllables = speech.syllables(lines[i].text, l);
        endings << (out[i].heading ? QString() : speech.ending(lines[i].text, l));
    }
    for (size_t from = 0; from < lines.size();) {
        if (!isSung(lines[from])) { ++from; continue; }
        size_t to = from;
        while (to < lines.size() && isSung(lines[to])) ++to;
        int letters = 0;
        for (size_t i = from; i < to; ++i) {
            const QString& e = endings[int(i)];
            if (out[i].rhyme >= 0 || e.isEmpty()) continue;
            bool found = false;
            for (size_t j = i + 1; j < to; ++j) if (endings[int(j)] == e) { out[j].rhyme = letters; found = true; }
            if (found) out[i].rhyme = letters++;
        }
        from = to;
    }
    return out;
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------
namespace {
struct Timed { double from = 0; QString text; };

std::vector<Timed> timedLines(const Project& p) {       // headings are for the writer, not for the listener
    std::vector<Timed> out;
    const TempoMap map = p.tempoMap();
    for (const auto& l : p.lyrics) if (l.tick >= 0 && !isHeading(l.text)) out.push_back({ map.secondsAt(l.tick), l.text.trimmed() });
    std::stable_sort(out.begin(), out.end(), [](const Timed& a, const Timed& b) { return a.from < b.from; });
    return out;
}

QString two(int n) { return QStringLiteral("%1").arg(n, 2, 10, QLatin1Char('0')); }
} // namespace

QString toLrc(const Project& p) {
    const auto lines = timedLines(p);
    if (lines.empty()) return {};
    QString out = QStringLiteral("[ti:%1]\n[re:Halfstar Studio]\n").arg(p.title);
    for (const auto& l : lines) {
        const int hundredths = int(std::lround(l.from * 100));
        out += QStringLiteral("[%1:%2.%3]%4\n").arg(two(hundredths / 6000), two(hundredths / 100 % 60), two(hundredths % 100), l.text);
    }
    return out;
}

QString toSrt(const Project& p) {
    const auto lines = timedLines(p);
    const auto time = [](double seconds) {
        const int ms = int(std::lround(seconds * 1000));
        return QStringLiteral("%1:%2:%3,%4").arg(two(ms / 3600000), two(ms / 60000 % 60), two(ms / 1000 % 60)).arg(ms % 1000, 3, 10, QLatin1Char('0'));
    };
    QString out;
    int number = 0;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].text.isEmpty()) continue;
        // Until the next one; a line does not stay on screen while nobody sings
        const double most = lines[i].from + 8;
        const double to = i + 1 < lines.size() ? std::min(most, lines[i + 1].from) : lines[i].from + 5;
        if (to <= lines[i].from) continue;
        out += QStringLiteral("%1\n%2 --> %3\n%4\n\n").arg(QString::number(++number), time(lines[i].from), time(to), lines[i].text);
    }
    return out;
}

bool fromLrc(Project& p, const QString& file) {
    static const QRegularExpression stamp(QStringLiteral("\\G\\s*\\[(\\d{1,3}):(\\d{1,2}(?:[.:]\\d{1,3})?)\\]"));
    static const QRegularExpression offsetTag(QStringLiteral("^\\s*\\[offset:\\s*([+-]?\\d+)\\s*\\]"), QRegularExpression::CaseInsensitiveOption | QRegularExpression::MultilineOption);
    static const QRegularExpression wordStamp(QStringLiteral("<\\d{1,3}:\\d{1,2}(?:[.:]\\d{1,3})?>"));
    const auto o = offsetTag.match(file);
    const double offset = o.hasMatch() ? o.captured(1).toDouble() / 1000 : 0;      // a positive one shows the words earlier
    std::vector<Timed> lines;
    for (QString line : file.split(QLatin1Char('\n'))) {
        line.remove(QLatin1Char('\r'));
        std::vector<double> times;      // a line that comes back has several
        qsizetype end = 0;
        for (auto it = stamp.globalMatch(line); it.hasNext();) {
            const auto m = it.next();
            times.push_back(m.captured(1).toInt() * 60 + m.captured(2).replace(QLatin1Char(':'), QLatin1Char('.')).toDouble());
            end = m.capturedEnd();
        }
        const QString words = line.mid(end).remove(wordStamp).trimmed();
        for (const double t : times) lines.push_back({ std::max(0., t - offset), words });
    }
    if (lines.empty()) return false;
    std::stable_sort(lines.begin(), lines.end(), [](const Timed& a, const Timed& b) { return a.from < b.from; });
    const TempoMap map = p.tempoMap();
    p.lyrics.clear();
    for (const auto& l : lines) p.lyrics.push_back({ p.newId(), int(std::lround(map.tickAt(l.from))), l.text });
    return true;
}

} // namespace halfstar::lyrics

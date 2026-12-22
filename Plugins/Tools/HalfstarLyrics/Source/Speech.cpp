// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "Speech.h"

#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace halfstar::lyrics {

QStringList wordsOf(const QString& line) {
    static const QRegularExpression word(QStringLiteral("[\\p{L}\\p{M}]+(?:['’][\\p{L}\\p{M}]+)*'?"));
    QStringList out;
    for (auto it = word.globalMatch(line.toLower()); it.hasNext();) out << it.next().captured().replace(QChar(u'’'), QLatin1Char('\''));
    return out;
}

Language guessLanguage(const QString& text) {
    static const QSet<QString> english { "the", "and", "you", "i'm", "my", "it's", "is", "to", "of", "that", "this", "with", "don't", "your", "we", "she", "he", "are", "was", "love", "know", "just", "all", "when", "like", "what", "no", "be", "got", "can't", "i'll", "i" };
    static const QSet<QString> french { "le", "les", "je", "et", "tu", "un", "une", "des", "est", "pas", "que", "qui", "dans", "pour", "j'ai", "c'est", "mon", "ma", "mes", "ton", "ta", "du", "nous", "vous", "il", "elle", "sur", "au", "avec", "moi", "toi", "plus", "mais", "ou", "où", "ça" };
    // Spanish, Italian, Portuguese and German: said as they are written
    static const QSet<QString> others { "el", "los", "las", "y", "es", "una", "con", "por", "para", "mi", "yo", "hay", "te", "lo", "di", "che", "non", "per", "sono", "è", "não", "você", "meu", "uma", "em", "der", "die", "das", "und", "ich", "nicht", "ist", "du", "mein", "ein" };
    int en = 0, fr = 0, other = 0, total = 0;
    for (const QString& w : wordsOf(text)) {
        ++total;
        en += english.contains(w);
        fr += french.contains(w) || w.startsWith(QLatin1String("l'")) || w.startsWith(QLatin1String("j'")) || w.startsWith(QLatin1String("d'")) || w.startsWith(QLatin1String("qu'"));
        other += others.contains(w);
    }
    // A few words are enough to tell: they are the ones that come back all the time
    if (other > 0 && other >= std::max(en, fr)) return Language::Other;
    if (!en && !fr) return total < 12 ? Language::English : Language::Other;
    return fr > en ? Language::French : Language::English;
}

Speech& Speech::get() {
    static Speech s;
    return s;
}

bool Speech::load(const QString& folder) {
    if (loaded()) return true;
    m_folder = folder;
    QFile f(folder + QStringLiteral("/english.txt"));
    if (!f.open(QIODevice::ReadOnly)) return false;
    m_english.reserve(54000);
    while (!f.atEnd()) {        // "night 11yT": how common it is, its syllables, its last sounds
        const QByteArray line = f.readLine().trimmed();
        const int space = int(line.indexOf(' '));
        if (space < 1 || line.size() < space + 4) continue;
        m_english.insert(QString::fromLatin1(line.left(space)), { line[space + 1] - '0', line[space + 2] - '0', QString::fromLatin1(line.mid(space + 3)) });
    }
    return loaded();
}

namespace {

// Groups of vowels, for what is in no dictionary
int vowelGroups(const QString& w, const QString& vowels, int* lastAt = nullptr) {
    int n = 0;
    bool in = false;
    for (int i = 0; i < w.size(); ++i) {
        const bool v = vowels.contains(w[i]);
        if (v && !in) { ++n; if (lastAt) *lastAt = i; }
        in = v;
    }
    return n;
}

const QString& frenchVowels() { static const QString v = QStringLiteral("aeiouy2@AIO"); return v; }

// "ils chantent": the end of a verb with several people is silent. Anywhere else, it is the one of "vent"
bool isPluralVerb(const QStringList& words, int i) {
    if (!words[i].endsWith(QLatin1String("ent"))) return false;
    for (int back = 1; back <= 3 && i - back >= 0; ++back) {
        const QString& w = words[i - back];
        if (w == QLatin1String("ils") || w == QLatin1String("elles") || w == QLatin1String("qu'ils") || w == QLatin1String("qu'elles") || w == QLatin1String("s'ils")) return !words[i].endsWith(QLatin1String("ment")) || words[i] == QLatin1String("aiment") || words[i] == QLatin1String("dorment");
    }
    return false;
}

// Spanish, Italian, Portuguese...: letters are said as they are written. Two vowels are one syllable
// unless both are strong ones
const QString& strong() { static const QString v = QStringLiteral("aeoáéíóúàèìòùâêôãõäöå"); return v; }
const QString& anyVowel() { static const QString v = strong() + QStringLiteral("iuyüïî"); return v; }

std::vector<int> otherSyllables(const QString& w) {     // where the vowel of each one is
    std::vector<int> at;
    for (int i = 0; i < w.size(); ++i) {
        if (!anyVowel().contains(w[i])) continue;
        const bool follows = i > 0 && anyVowel().contains(w[i - 1]);
        if (!follows) { if (!(w[i] == QLatin1Char('u') && i > 0 && w[i - 1] == QLatin1Char('q'))) at.push_back(i); }
        else if (strong().contains(w[i])) {
            if (strong().contains(w[i - 1]) || at.empty()) at.push_back(i); else at.back() = i;
        }
    }
    return at;
}

} // namespace

Speech::Word Speech::english(const QString& word) const {
    if (const auto it = m_english.find(word); it != m_english.end()) return *it;
    if (word.endsWith(QLatin1Char('\''))) {     // singin'
        if (const auto it = m_english.find(word.chopped(1) + QLatin1Char('g')); it != m_english.end()) return *it;
        return english(word.chopped(1));
    }
    if (word.endsWith(QLatin1String("'s"))) {
        Word w = english(word.chopped(2));
        const QChar last = w.ending.isEmpty() ? QChar() : w.ending.back();
        if (QStringLiteral("SZXCJI").contains(last)) { ++w.syllables; w.ending += QStringLiteral("iZ"); }
        else w.ending += QStringLiteral("PTKFO").contains(last) ? QLatin1Char('S') : QLatin1Char('Z');
        return w;
    }
    // Guessed: groups of vowels, without the e that is not heard at the end
    QString w = word;
    if (w.size() > 3 && w.endsWith(QLatin1Char('e')) && !w.endsWith(QLatin1String("le"))) w.chop(1);
    else if (w.size() > 4 && w.endsWith(QLatin1String("ed")) && !w.endsWith(QLatin1String("ted")) && !w.endsWith(QLatin1String("ded"))) w.remove(w.size() - 2, 1);
    int at = 0;
    const int n = vowelGroups(w, QStringLiteral("aeiouy"), &at);
    return { 7, std::max(1, n), QLatin1Char('~') + word.mid(at) };       // only rhymes with what is written the same way
}

int Speech::syllables(const QString& line, Language l) const {
    const QStringList words = wordsOf(line);
    int n = 0;
    for (int i = 0; i < words.size(); ++i) {
        switch (l) {
        case Language::English: n += english(words[i]).syllables; break;
        case Language::French: for (const QChar c : sayFrench(words[i], isPluralVerb(words, i))) n += frenchVowels().contains(c); break;
        case Language::Other: n += int(otherSyllables(words[i]).size()); break;
        }
    }
    return n;
}

QStringList Speech::split(const QString& word, Language l) const {
    const QString w = word.toLower();
    const int wanted = syllables(word, l);
    if (wanted < 2) return { word };
    // Where the vowels are, one group for each syllable
    static const QString vowels = QStringLiteral("aeiouyàâäéèêëîïôöùûüœæáíóúãõìò");
    const auto isVowel = [&](int i) { return i >= 0 && i < w.size() && vowels.contains(w[i]); };
    std::vector<std::pair<int, int>> groups;        // first letter, letter after the last
    for (int i = 0; i < w.size(); ++i) {
        if (!isVowel(i)) continue;
        if (i > 0 && w[i] == QLatin1Char('u') && w[i - 1] == QLatin1Char('q')) continue;        // "quiet"
        if (w[i] == QLatin1Char('y') && isVowel(i + 1) && !isVowel(i - 1)) continue;            // "you", "beyond"
        int to = i + 1;
        while (isVowel(to) && !(l == Language::French && w[to] == QLatin1Char('y') && isVowel(to + 1))) ++to;     // "vo-yage"
        groups.push_back({ i, to });
        i = to - 1;
    }
    // An e that is written and not said: at the end, in "loved" and in "lonely", then anywhere
    const auto silent = [&](size_t g, int pass) {
        const auto [a, b] = groups[g];
        if (b - a != 1 || w[a] != QLatin1Char('e')) return false;
        const QString rest = w.mid(b);
        if (pass == 0) return rest.isEmpty() || rest == QLatin1String("s") || rest == QLatin1String("d") || rest == QLatin1String("nt");
        if (pass == 1) return g > 0 && (rest.startsWith(QLatin1String("ly")) || rest.startsWith(QLatin1String("less")) || rest.startsWith(QLatin1String("ness")) || rest.startsWith(QLatin1String("ful")) || rest.startsWith(QLatin1String("ment")));
        return g > 0;
    };
    for (int pass = 0; pass < 3; ++pass)
        for (size_t g = groups.size(); g-- > 0 && int(groups.size()) > wanted;) if (silent(g, pass)) groups.erase(groups.begin() + long(g));
    while (int(groups.size()) > wanted) groups.pop_back();
    // Two vowels that are said apart: "be-ing", "ou-bli-er". Those that usually make one sound come last
    static const QSet<QString> oneSound { "ou", "au", "eau", "ai", "ei", "eu", "oi", "oeu", "ea", "ee", "oo", "ie" };
    for (const bool any : { false, true }) for (size_t g = 0; g < groups.size() && int(groups.size()) < wanted; ++g) {
        const auto [a, b] = groups[g];
        if (b - a < 2 || (!any && oneSound.contains(w.mid(a, b - a)) && !(l == Language::French && w[a] == QLatin1Char('i')))) continue;
        int cut = a + 1;
        for (int i = a + 1; i < b - 1; ++i) if (w[i] == QLatin1Char('y')) cut = i + 1;     // "play-ing"
        groups[g].second = cut;
        groups.insert(groups.begin() + long(g) + 1, { cut, b });
    }
    // Between two vowels, one consonant goes with the second; of several, those that begin a syllable together
    static const QSet<QString> together { "bl", "br", "ch", "cl", "cr", "dr", "fl", "fr", "gl", "gn", "gr", "gu", "ph", "pl", "pr", "qu", "sh", "th", "tr", "vr", "wh" };
    QStringList out;
    int from = 0;
    for (size_t g = 0; g + 1 < groups.size(); ++g) {
        const int a = groups[g].second, b = groups[g + 1].first;
        int cut = b;
        if (b > a) cut = b - 1;
        if (b - a >= 2 && together.contains(w.mid(b - 2, 2)) && !(l == Language::English && w.mid(b - 2, 2) == QLatin1String("gn"))) cut = b - 2;
        const QString between = w.mid(a, b - a);
        if (const qsizetype quote = between.indexOf(QLatin1Char('\'')); quote > 0) cut = a + int(quote) - 1;     // "au-jour-d'hui"
        if (l == Language::English && g + 2 == groups.size()) {
            const QString end = w.mid(b);
            if (end == QLatin1String("e") && between.size() >= 2 && between.back() == QLatin1Char('l')) cut = b - 2;        // "lit-tle"
            else if (end == QLatin1String("ing") && between.endsWith(QLatin1String("th")) && between.size() > 2) cut = b - 2;     // "some-thing"
            else if (end == QLatin1String("ing") && !(between.size() == 2 && between[0] == between[1] && !QStringLiteral("ls").contains(between[0]))) cut = b;     // "hold-ing", but "run-ning"
        }
        if (from + 1 >= w.size()) break;
        cut = std::clamp(cut, from + 1, int(w.size()) - 1);
        out << word.mid(from, cut - from);
        from = cut;
    }
    out << word.mid(from);
    return out;
}

QString Speech::ending(const QString& line, Language l) const {
    const QStringList words = wordsOf(line);
    if (words.isEmpty()) return {};
    const QString& last = words.back();
    if (l == Language::English) return english(last).ending;
    if (l == Language::French) {
        QString said = sayFrench(last, isPluralVerb(words, int(words.size()) - 1));
        if (said.endsWith(QLatin1Char('@'))) said.back() = QLatin1Char('2');
        int at = int(said.size()) - 1;
        while (at > 0 && !frenchVowels().contains(said[at])) --at;
        return at < 0 ? QString() : said.mid(at);
    }
    // The stress is on the last syllable but one, or on the last when the word ends with a consonant
    const std::vector<int> at = otherSyllables(last);
    if (at.empty()) return last;
    for (const int i : at) if (QStringLiteral("áéíóúàèìòù").contains(last[i])) return last.mid(i);
    const bool open = anyVowel().contains(last.back()) || last.endsWith(QLatin1Char('s')) || last.endsWith(QLatin1Char('n'));
    return last.mid(open && at.size() > 1 ? at[at.size() - 2] : at.back());
}

// ---------------------------------------------------------------------------
// Rhymes
// ---------------------------------------------------------------------------
static QString vowelsOf(const QString& ending, Language l) {       // in English, they are the sounds in lower case
    QString out;
    for (const QChar c : ending) if (l == Language::French ? frenchVowels().contains(c) : c.isLower()) out += c;
    return out;
}

// Consonants that sound alike: "time" is nearer to "line" than to "like"
static int family(QChar consonant, Language l) {
    static const QStringList english { "MNQ", "PTK", "BDG", "FSOXH", "VZEI", "LR", "CJ" }, french { "mnN", "ptk", "bdg", "fsS", "vzZ", "lrj" };
    const QStringList& all = l == Language::French ? french : english;
    for (int i = 0; i < all.size(); ++i) if (all[i].contains(consonant)) return i;
    return -1;
}

const Speech::Index& Speech::index(Language l) const {
    Index& x = m_indexes[l == Language::French];
    if (!x.words.empty()) return x;
    if (l == Language::French) {
        QFile f(m_folder + QStringLiteral("/french.txt"));
        if (f.open(QIODevice::ReadOnly)) while (!f.atEnd()) {
            Entry e;
            e.word = QString::fromUtf8(f.readLine()).trimmed();
            if (e.word.isEmpty()) continue;
            const QString said = sayFrench(e.word);
            for (const QChar c : said) e.syllables += frenchVowels().contains(c);
            e.ending = ending(e.word, l);
            if (const qsizetype at = said.size() - e.ending.size() - 1; at >= 0) e.before = said[at];
            e.common = int(x.words.size()) / 1200;      // the file begins with the most common ones
            x.words.push_back(std::move(e));
        }
    } else {
        x.words.reserve(size_t(m_english.size()));
        for (auto it = m_english.begin(); it != m_english.end(); ++it) x.words.push_back({ it.key(), it->ending, it->common, it->syllables, {} });
    }
    for (int i = 0; i < int(x.words.size()); ++i) {
        const Entry& e = x.words[size_t(i)];
        if (e.ending.isEmpty()) continue;
        x.byEnding[e.ending].push_back(i);
        x.byVowels[vowelsOf(e.ending, l)].push_back(i);
    }
    return x;
}

std::vector<Speech::Rhyme> Speech::rhymes(const QString& word, Language l, int syllables, int most) const {
    const QString w = wordsOf(word).value(0), end = ending(w, l);
    if (end.isEmpty() || l == Language::Other) return {};
    const Index& x = index(l);
    QChar before;
    if (l == Language::French) if (const QString said = sayFrench(w); said.size() > end.size()) before = said[said.size() - end.size() - 1];
    const auto pick = [&](const std::vector<int>& from, bool close, int count, std::vector<Rhyme>& out) {
        std::vector<int> found;
        QSet<QString> here;
        const int near = family(end.back(), l);
        for (const int i : from) {
            const Entry& e = x.words[size_t(i)];
            if (e.word == w || (close && e.ending == end) || (syllables && (syllables >= 4 ? e.syllables < 4 : e.syllables != syllables))) continue;
            // Nearly the same: one ends with a vowel and the other does not, and nobody hears a rhyme
            if (close && (e.ending.back() == vowelsOf(e.ending, l).back()) != (end.back() == vowelsOf(end, l).back())) continue;
            if (l == Language::English && e.word.endsWith(QLatin1String("'s"))) continue;
            found.push_back(i);
            if (l == Language::French) here.insert(e.word);
        }
        // "rêves" says nothing more than "rêve"
        std::erase_if(found, [&](int i) { const QString& t = x.words[size_t(i)].word; return t.endsWith(QLatin1Char('s')) && here.contains(t.chopped(1)); });
        std::stable_sort(found.begin(), found.end(), [&](int a, int b) {
            const Entry &p = x.words[size_t(a)], &q = x.words[size_t(b)];
            // An ending of a single vowel is a poor rhyme: the consonant before it makes it a good one
            if (l == Language::French && end.size() == 1 && (p.before == before) != (q.before == before)) return p.before == before;
            if (close) if (const bool pn = family(p.ending.back(), l) == near, qn = family(q.ending.back(), l) == near; pn != qn) return pn;
            if (p.common != q.common) return p.common < q.common;
            if (p.syllables != q.syllables) return p.syllables < q.syllables;
            return p.word < q.word;
        });
        for (int i = 0; i < std::min(count, int(found.size())); ++i) out.push_back({ x.words[size_t(found[size_t(i)])].word, x.words[size_t(found[size_t(i)])].syllables, close });
    };
    std::vector<Rhyme> out;
    pick(x.byEnding.value(end), false, most, out);
    pick(x.byVowels.value(vowelsOf(end, l)), true, most / 3, out);
    return out;
}

} // namespace halfstar::lyrics

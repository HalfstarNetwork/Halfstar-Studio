// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "Speech.h"

#include <QFile>
#include <QRegularExpression>
#include <QSet>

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

bool Speech::load(const QString& path) {
    if (loaded()) return true;
    QFile f(path);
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

} // namespace halfstar::lyrics

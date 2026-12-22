// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// French words read aloud. Spelling says nearly everything: silent letters at the end first, then
// the groups of letters from left to right, the longest ones first.
#include "Speech.h"

#include <QSet>

namespace halfstar::lyrics {

namespace {

bool isVowel(QChar c) { return QStringLiteral("aeiouyéïë").contains(c); }

// One letter for each way of writing the same sound: ê and è are é, œ is oe...
QString plain(const QString& word) {
    QString out;
    for (const QChar c : word) {
        switch (c.unicode()) {
        case u'à': case u'â': out += QLatin1Char('a'); break;
        case u'è': case u'ê': out += QChar(u'é'); break;
        case u'î': out += QLatin1Char('i'); break;
        case u'ô': out += QLatin1Char('o'); break;
        case u'ù': case u'û': case u'ü': out += QLatin1Char('u'); break;
        case u'œ': out += QStringLiteral("oe"); break;
        case u'æ': out += QChar(u'é'); break;
        case u'\'': case u'\u2019': case u'-': break;
        default: out += c;
        }
    }
    return out;
}

const QHash<QString, QString>& exceptions() {
    static const QHash<QString, QString> all {
        { "est", "e" }, { "femme", "fam" }, { "femmes", "fam" }, { "monsieur", "m@sj2" }, { "fils", "fis" }, { "os", "os" }, { "as", "a" },
        { "ville", "vil" }, { "villes", "vil" }, { "mille", "mil" }, { "tranquille", "trAkil" }, { "tranquilles", "trAkil" }, { "pays", "pei" },
        { "oeil", "2j" }, { "yeux", "j2" }, { "eu", "y" }, { "sens", "sAs" }, { "clef", "kle" }, { "aout", "ut" }, { "hélas", "elas" }, { "ours", "urs" },
        { "sud", "syd" }, { "chaos", "kao" }, { "choeur", "k2r" }, { "choeurs", "k2r" }, { "écho", "eko" }, { "second", "s@gO" }, { "doigt", "dwa" }, { "doigts", "dwa" },
        { "sept", "set" }, { "huit", "Yit" }, { "six", "sis" }, { "dix", "dis" }, { "net", "net" }, { "bus", "bys" }, { "gars", "ga" },
        { "examen", "egzamI" }, { "solennel", "solanel" }, { "poele", "pwal" }, { "automne", "oton" }, { "tabac", "taba" }, { "album", "albom" }, { "maximum", "maksimom" },
        { "faisons", "f@zO" }, { "faisait", "f@ze" }, { "faisais", "f@ze" }, { "ai", "e" }, { "aie", "e" }, { "aient", "e" }, { "ait", "e" }, { "but", "byt" }, { "brut", "bryt" },
    };
    return all;
}

// Words in -er whose r is heard
const QSet<QString>& soundedR() {
    static const QSet<QString> all { "mer", "fer", "ver", "cher", "hier", "fier", "hiver", "enfer", "amer", "ter", "cancer", "super", "désert", "cuiller", "éther", "rocker", "joker", "poker", "laser", "leader", "gangster" };
    return all;
}

// Takes the silent letters of the end away. mute: a consonant before a silent e is heard
QString withoutSilentEnd(QString w, bool verb, bool& mute) {
    mute = false;
    const auto otherVowel = [&](int end) { for (int i = 0; i < end; ++i) if (isVowel(w[i]) && !(w[i] == QLatin1Char('u') && i > 0 && w[i - 1] == QLatin1Char('q'))) return true; return false; };
    const auto cut = [&](int n) { w.chop(n); };
    if (w.endsWith(QLatin1String("aient"))) { cut(3); return w; }
    if (verb && w.endsWith(QLatin1String("ent")) && otherVowel(int(w.size()) - 3)) { cut(3); mute = true; return w; }
    if (w.endsWith(QLatin1String("es"))) {
        if (otherVowel(int(w.size()) - 2)) { cut(2); mute = true; } else { cut(2); w += QChar(u'é'); }
        return w;
    }
    if (w.endsWith(QLatin1Char('e'))) { if (otherVowel(int(w.size()) - 1)) { cut(1); mute = true; } return w; }
    if (w.endsWith(QLatin1String("ez")) || w.endsWith(QLatin1String("ed")) || (w.endsWith(QLatin1String("er")) && !soundedR().contains(w))) { cut(2); w += QChar(u'é'); return w; }
    for (bool more = true; more && w.size() > 1;) {
        const QChar last = w.back(), before = w[w.size() - 2];
        more = false;
        if (last == QLatin1Char('s') || last == QLatin1Char('d')) more = before != last;
        else if (last == QLatin1Char('x')) more = before == QLatin1Char('u') || before == QLatin1Char('i');
        else if (last == QLatin1Char('t')) {
            if (before == QLatin1Char('e')) { cut(2); w += QChar(u'é'); return w; }
            more = !QStringLiteral("scpt").contains(before);
        } else if (last == QLatin1Char('p')) more = before == QLatin1Char('m') || before == QLatin1Char('u') || w.endsWith(QLatin1String("rop")) || w.endsWith(QLatin1String("lop")) || w.endsWith(QLatin1String("rp"));
        else if (last == QLatin1Char('g')) more = before == QLatin1Char('n') || before == QLatin1Char('r');
        else if (last == QLatin1Char('c')) more = before == QLatin1Char('n');
        else if (last == QLatin1Char('b')) more = before == QLatin1Char('m');
        if (more) cut(1);
    }
    return w;
}

} // namespace

QString sayFrench(const QString& word, bool verb) {
    const QString whole = plain(word.toLower());
    if (const auto it = exceptions().find(whole); it != exceptions().end()) return it.value();
    bool mute = false;
    const QString w = withoutSilentEnd(whole, verb, mute);
    const int n = int(w.size());
    const auto at = [&](int i) { return i >= 0 && i < n ? w[i] : QChar(u' '); };
    const auto vowelAt = [&](int i) { return isVowel(at(i)); };
    const auto soft = [&](int i) { return QStringLiteral("eiyéïë").contains(at(i)); };      // after c and g
    QString out;
    int i = 0;
    const auto is = [&](const char* s) { const QLatin1String l(s); return QStringView(w).mid(i).startsWith(l); };
    // "an" is one sound before a consonant, and two in "ananas" and "année"
    const auto nasal = [&](const char* s) {
        if (!is(s)) return false;
        const QChar next = at(i + int(qstrlen(s)));
        const bool silentE = mute && i + int(qstrlen(s)) == n;       // "une", "cabane"
        return !silentE && !isVowel(next) && next != QLatin1Char('n') && next != QLatin1Char('m') && next != QLatin1Char('h');
    };
    const auto put = [&](const char* sounds, int letters) { out += QLatin1String(sounds); i += letters; };
    // "ill" and a final "il" after a vowel: travail, feuille
    const auto yod = [&](const char* vowel) {
        const int len = int(qstrlen(vowel));
        if (!is(vowel)) return 0;
        const QStringView rest = QStringView(w).mid(i + len);
        return rest.startsWith(QLatin1String("ill")) ? len + 3 : rest == QLatin1String("il") ? len + 2 : 0;
    };
    while (i < n) {
        const QChar c = w[i];
        int k = 0;
        if (isVowel(c)) {
            // y between two vowels belongs to both: "voyage" is "voi-yage"
            if (c == QLatin1Char('y') && vowelAt(i + 1) && (i == 0 || vowelAt(i - 1))) put("j", 1);
            else if ((k = yod("eu")) || (k = yod("oe")) || (k = yod("ue"))) put("2j", k);
            else if ((k = yod("ou"))) put("uj", k);
            else if ((k = yod("a"))) put("aj", k);
            else if ((k = yod("e"))) put("ej", k);
            else if (nasal("ain") || nasal("ein") || nasal("aim")) put("I", 3);
            else if (nasal("oin")) put("wI", 3);
            else if (is("ien") && (i + 3 == n || (at(i + 3) == QLatin1Char('d')) || at(i + 3) == QLatin1Char('s')) && !mute
                     && !whole.endsWith(QLatin1String("cient")) && !whole.endsWith(QLatin1String("patient")) && !whole.endsWith(QLatin1String("lient")) && !whole.endsWith(QLatin1String("rient"))) put("jI", 3);
            else if (QStringView(w).mid(i) == QStringLiteral("éen") && !mute) put("eI", 3);
            else if (nasal("an") || nasal("am") || nasal("en") || nasal("em")) put("A", 2);
            else if (nasal("in") || nasal("im") || nasal("yn") || nasal("ym") || nasal("un") || nasal("um")) put("I", 2);
            else if (nasal("on") || nasal("om")) put("O", 2);
            else if (is("eau")) put("o", 3);
            else if (is("au")) put("o", 2);
            else if (is("oeu")) put("2", 3);
            else if (is("eu") || is("oe")) put("2", 2);
            else if (is("oy") && vowelAt(i + 2)) put("waj", 2);
            else if (is("oi")) put("wa", 2);
            else if (is("ou")) put(vowelAt(i + 2) ? "w" : "u", 2);
            else if ((is("ay") || is("ey")) && vowelAt(i + 2)) put("ej", 2);
            else if (is("ai") || is("ei") || is("ay") || is("ey")) put("e", 2);
            else if (is("ui")) put("Yi", 2);
            else if (c == QLatin1Char('u')) put("y", 1);
            else if (c == QLatin1Char('i') || c == QLatin1Char('y')) {
                // "crier" keeps its two syllables, "nation" has one there
                const bool cluster = i >= 2 && (at(i - 1) == QLatin1Char('r') || at(i - 1) == QLatin1Char('l')) && !vowelAt(i - 2);
                if (i > 0 && !vowelAt(i - 1) && is("ill") && (vowelAt(i + 3) || mute)) put("ij", 3);
                else put(vowelAt(i + 1) ? (cluster ? "ij" : "j") : "i", 1);
            } else if (c == QChar(u'ï')) put(vowelAt(i + 1) ? "j" : "i", 1);
            else if (c == QChar(u'é') || c == QChar(u'ë')) put("e", 1);
            else if (c == QLatin1Char('e')) {
                // Open before two consonants or the last one ("reste", "mer"), otherwise barely heard ("petite")
                int consonants = 0;
                while (i + 1 + consonants < n && !vowelAt(i + 1 + consonants)) ++consonants;
                const QString after = w.mid(i + 1, consonants);
                const bool pair = consonants == 2 && (after == QLatin1String("ch") || after == QLatin1String("ph") || after == QLatin1String("th") || after == QLatin1String("gn") || after == QLatin1String("qu")
                                                      || (after[1] == QLatin1Char('r') && after[0] != QLatin1Char('r')) || (after[1] == QLatin1Char('l') && after[0] != QLatin1Char('l')));
                const bool last = i + 1 + consonants >= n;
                put(consonants > 0 && (last || after[0] == QLatin1Char('x') || (consonants >= 2 && !pair)) ? "e" : "@", 1);
            } else put(c == QLatin1Char('a') ? "a" : "o", 1);
            continue;
        }
        const bool twice = at(i + 1) == c;
        if (is("chr")) put("kr", 3);
        else if (is("ch") || is("sh")) put("S", 2);
        else if (is("sch")) put("S", 3);
        else if (is("ph")) put("f", 2);
        else if (is("th")) put("t", 2);
        else if (is("gn")) put("N", 2);
        else if (is("qu")) put("k", 2);
        else if (is("gueil")) put("g", 1);       // "orgueil"
        else if (is("gu") && (soft(i + 2) || i + 2 == n)) put("g", 2);
        else if (is("ge") && QStringLiteral("aou").contains(at(i + 2))) put("Z", 2);
        else if (c == QLatin1Char('g')) put(soft(i + 1) || (mute && i + 1 == n) ? "Z" : "g", twice ? 2 : 1);
        else if (is("sc") && soft(i + 2)) put("s", 2);
        else if (c == QLatin1Char('c')) { if (twice && soft(i + 2)) put("ks", 2); else put(soft(i + 1) || (mute && i + 1 == n) ? "s" : "k", twice ? 2 : 1); }
        else if (c == QChar(u'ç')) put("s", 1);
        else if ((is("tion") || is("tieu") || is("tiel")) && i > 0 && at(i - 1) != QLatin1Char('s')) put("s", 1);
        else if (c == QLatin1Char('s')) put(!twice && vowelAt(i - 1) && (vowelAt(i + 1) || (mute && i + 1 == n)) ? "z" : "s", twice ? 2 : 1);
        else if (c == QLatin1Char('x')) put("ks", 1);
        else if (c == QLatin1Char('j')) put("Z", 1);
        else if (c == QLatin1Char('q')) put("k", 1);
        else if (c == QLatin1Char('h')) ++i;
        else { if (c.isLetter()) out += c; i += twice ? 2 : 1; }
    }
    return out;
}

} // namespace halfstar::lyrics

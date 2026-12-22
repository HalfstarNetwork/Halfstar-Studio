// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// How words sound: the syllables of a line and what it rhymes with. English words are looked up in a
// dictionary (Content/Words/english.txt); French ones are read aloud with the rules of the language.
#include <QHash>
#include <QString>
#include <QStringList>

#include <vector>

namespace halfstar::lyrics {

enum class Language { English, French, Other };

// The language most of the words are in, from the small ones that come back all the time
Language guessLanguage(const QString& text);

class Speech {
public:
    static Speech& get();
    // The folder of the lists of words: english.txt, with how they sound, and french.txt. Without the first
    // one, English words are guessed from how they are written
    bool load(const QString& folder);
    bool loaded() const { return !m_english.isEmpty(); }

    int syllables(const QString& line, Language l) const;
    // A word in the pieces that are sung: "burning" is "bur" and "ning". Put together, they are the word
    QStringList split(const QString& word, Language l) const;
    // The last sounds of a line, the same for two lines that rhyme. Empty when there are no words
    QString ending(const QString& line, Language l) const;

    struct Rhyme {
        QString word;
        int syllables = 0;
        bool close = false;     // the same vowels, but not the same end: "time" and "mine"
    };
    // Words that rhyme with this one, the most common first, then those that nearly do.
    // syllables: only the words of this length, 4 for longer ones too, 0 for all
    std::vector<Rhyme> rhymes(const QString& word, Language l, int syllables = 0, int most = 160) const;

private:
    struct Word {
        int common = 0;         // 1 used all the time, up to 7
        int syllables = 0;
        QString ending;
    };
    Word english(const QString& word) const;
    // The words of a language by their last sounds, made when rhymes are looked for
    struct Entry {
        QString word, ending;
        int common = 0, syllables = 0;
        QChar before;           // the sound before the ending: "chanter" is closer to "planter" than to "aimer"
    };
    struct Index { std::vector<Entry> words; QHash<QString, std::vector<int>> byEnding, byVowels; };
    const Index& index(Language l) const;
    mutable Index m_indexes[2];
    QHash<QString, Word> m_english;
    QString m_folder;
};

// The words of a line, in lower case, without what is around them: "Don't stop!" -> don't, stop
QStringList wordsOf(const QString& line);
// A French word as it is said, one letter per sound: a e i o u y 2 @ for the vowels (2 as in "peu", @ the
// e of "petite"), A I O for those of "an", "in" and "on". verb: "chantent", whose end is silent
QString sayFrench(const QString& word, bool verb = false);

} // namespace halfstar::lyrics

// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// How words sound: the syllables of a line and what it rhymes with. English words are looked up in a
// dictionary (Content/Words/english.txt); French ones are read aloud with the rules of the language.
#include <QHash>
#include <QString>
#include <QStringList>

namespace halfstar::lyrics {

enum class Language { English, French, Other };

// The language most of the words are in, from the small ones that come back all the time
Language guessLanguage(const QString& text);

class Speech {
public:
    static Speech& get();
    // The dictionary of English words. Without it, they are guessed from how they are written
    bool load(const QString& path);
    bool loaded() const { return !m_english.isEmpty(); }

    int syllables(const QString& line, Language l) const;
    // The last sounds of a line, the same for two lines that rhyme. Empty when there are no words
    QString ending(const QString& line, Language l) const;

private:
    struct Word {
        int common = 0;         // 1 used all the time, up to 7
        int syllables = 0;
        QString ending;
    };
    Word english(const QString& word) const;
    QHash<QString, Word> m_english;
};

// The words of a line, in lower case, without what is around them: "Don't stop!" -> don't, stop
QStringList wordsOf(const QString& line);
// A French word as it is said, one letter per sound: a e i o u y 2 @ for the vowels (2 as in "peu", @ the
// e of "petite"), A I O for those of "an", "in" and "on". verb: "chantent", whose end is silent
QString sayFrench(const QString& word, bool verb = false);

} // namespace halfstar::lyrics

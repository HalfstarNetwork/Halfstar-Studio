// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// What the Lyrics tab shows and does. The text is edited as a whole; the model has one row per line,
// for what is written around it (time, syllables, rhymes) and for the prompter.
#include "Words.h"

#include <QAbstractListModel>
#include <QPointer>
#include <QQuickTextDocument>
#include <QTimer>

namespace halfstar::lyrics {

class Highlighter;

class LyricsController : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString text READ text NOTIFY textReplaced)      // follow edit() by yourself: it is not said again
    Q_PROPERTY(bool empty READ empty NOTIFY linesChanged)
    Q_PROPERTY(int timed READ timed NOTIFY linesChanged)        // lines that have a time
    Q_PROPERTY(int sung READ sung NOTIFY linesChanged)          // lines with words
    Q_PROPERTY(int current READ current NOTIFY currentChanged)  // the line being sung, -1: none
    Q_PROPERTY(int next READ next NOTIFY currentChanged)        // the one that follows, or waits for its time
    Q_PROPERTY(int beatsLeft READ beatsLeft NOTIFY currentChanged)  // before the next one, 0: nothing to wait for
    Q_PROPERTY(bool timing READ timing NOTIFY timingChanged)
    Q_PROPERTY(bool hasSections READ hasSections NOTIFY sectionsChanged)
    Q_PROPERTY(QStringList partNames READ partNames CONSTANT)
    Q_PROPERTY(QStringList languages READ languages CONSTANT)
    Q_PROPERTY(bool findsRhymes READ findsRhymes NOTIFY linesChanged)       // in this language
    Q_PROPERTY(int language READ language NOTIFY languageChanged)   // 0: found by itself
public:
    enum Role { WordsRole = Qt::UserRole + 1, HeadingRole, ColorRole, PlaceRole, TimedRole, SyllablesRole, RhymeRole, RhymeColorRole, FirstRole };
    explicit LyricsController(QObject* parent = nullptr);
    static LyricsController* instance() { return s_instance; }

    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : int(m_lines.size()); }
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString text() const { return m_text; }
    bool empty() const { return m_lines.empty(); }
    int timed() const;
    int sung() const;
    int current() const { return m_current; }
    int next() const { return m_next; }
    int beatsLeft() const { return m_beatsLeft; }
    bool timing() const { return m_timing; }
    bool hasSections() const;
    QStringList partNames() const;
    QStringList languages() const { return { QStringLiteral("Auto"), QStringLiteral("English"), QStringLiteral("French"), QStringLiteral("Other") }; }
    int language() const { return m_language; }
    bool findsRhymes() const { return m_spoken != Language::Other; }
    Q_INVOKABLE void setLanguage(int l);
    static QColor rhymeColor(int rhyme);

    // The colours of the headings and of the rhymes, in the text itself
    Q_INVOKABLE void attach(QQuickTextDocument* document);
    Q_INVOKABLE void edit(const QString& text);
    // The word to find rhymes for: the one of the cursor, or the last one of the line before while a line is
    // being written
    Q_INVOKABLE QString wordToRhyme(int cursor) const;
    // [{ word, syllables, close }], see Speech::rhymes
    Q_INVOKABLE QVariantList rhymes(const QString& word, int syllables) const;
    Q_INVOKABLE void finish();                          // what was typed becomes a step of the history

    // --- Time ---
    Q_INVOKABLE void goTo(int line);                    // moves the song there
    Q_INVOKABLE void placeAtPlayhead(int line);
    Q_INVOKABLE void nudge(int line, int steps);        // sixteenth notes
    Q_INVOKABLE void clearTime(int line, bool following);
    Q_INVOKABLE void placeOnSections();
    Q_INVOKABLE void startFromSections();
    // While the song plays, tap() at the beginning of each line. line: where to begin, -1: the first without a time
    Q_INVOKABLE void startTiming(int line);
    Q_INVOKABLE void tap();
    Q_INVOKABLE void back();                            // the last one was wrong
    Q_INVOKABLE void stopTiming();

    // --- Files ---
    Q_INVOKABLE void importFile();
    Q_INVOKABLE void exportFile(const QString& format);     // "lrc", "srt" or "txt"
    Q_INVOKABLE void copyAll() const;

signals:
    void textReplaced();        // by something else than edit(): undo, another project, a file
    void linesChanged();
    void currentChanged();
    void timingChanged();
    void sectionsChanged();
    void languageChanged();

private:
    void reload();              // the project changed
    void refresh();             // the rows, from the lines
    void change(const QString& label, const std::function<void(Project&)>& edit);
    void follow();              // what is sung now
    double heard() const;       // the place of the song that is in the ears, not in the sound card
    static LyricsController* s_instance;

    std::vector<LyricLine> m_lines;
    std::vector<LineInfo> m_info;
    std::vector<int> m_first;   // character of the text where each line begins
    QString m_text;
    TimeSignature m_meter;
    int m_language = 0;         // chosen
    Language m_spoken = Language::English;      // chosen or found
    int m_current = -1, m_next = -1, m_beatsLeft = 0;
    bool m_timing = false, m_wasLooping = false, m_pending = false;
    int m_wait = -1;            // timing: the line that waits for its time
    QString m_label;            // of the step of the history that is being made
    QTimer m_rest;
    QPointer<Highlighter> m_highlighter;
};

} // namespace halfstar::lyrics

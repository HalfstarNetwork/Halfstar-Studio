// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// The score, on sheets of paper: written and changed with the mouse and the keyboard. What is written
// goes to the clips of the project, like in the Piano roll and the Sequencer.
#include "Engraver.h"
#include "quick/CanvasItem.h"

#include <QElapsedTimer>
#include <functional>
#include <set>

namespace halfstar::score {

class ScoreView : public CanvasItem {
    Q_OBJECT
    Q_PROPERTY(int duration READ duration WRITE setDuration NOTIFY toolsChanged)            // 1 whole, 2 half, 4 quarter... 32
    Q_PROPERTY(bool dotted READ dotted WRITE setDotted NOTIFY toolsChanged)
    Q_PROPERTY(bool triplet READ triplet WRITE setTriplet NOTIFY toolsChanged)
    Q_PROPERTY(int accidental READ accidental WRITE setAccidental NOTIFY toolsChanged)      // of the next note: 0 as in the key, 1 sharp, 2 flat, 3 natural
    Q_PROPERTY(bool keyboard READ keyboard WRITE setKeyboard NOTIFY toolsChanged)           // notes are written with the letters
    Q_PROPERTY(bool allTracks READ allTracks WRITE setAllTracks NOTIFY optionsChanged)
    Q_PROPERTY(bool wholeSong READ wholeSong WRITE setWholeSong NOTIFY optionsChanged)
    Q_PROPERTY(int staves READ staves WRITE setStaves NOTIFY optionsChanged)                // auto, treble, bass, both
    Q_PROPERTY(int smallest READ smallest WRITE setSmallest NOTIFY optionsChanged)          // 0: 1/8, 1: 1/16, 2: 1/32
    Q_PROPERTY(bool hasInstrument READ hasInstrument NOTIFY scoreChanged)
    Q_PROPERTY(QString headerText READ headerText NOTIFY scoreChanged)
    Q_PROPERTY(int selected READ selected NOTIFY selectionChanged)
    Q_PROPERTY(int marks READ marks NOTIFY selectionChanged)                                // Note::Mark that all the selected notes have
    Q_PROPERTY(int scaleRoot READ scaleRoot NOTIFY scoreChanged)
    Q_PROPERTY(int scaleIndex READ scaleIndex NOTIFY scoreChanged)
    Q_PROPERTY(QStringList rootNames READ rootNames CONSTANT)
    Q_PROPERTY(QStringList scaleNames READ scaleNames CONSTANT)
    Q_PROPERTY(QRectF cursor READ cursor NOTIFY cursorMoved)                                // playhead, in the view; empty: not shown
public:
    explicit ScoreView(QQuickItem* parent = nullptr);
    QSize contentSize() const override;

    int duration() const { return m_duration; }
    void setDuration(int base);
    bool dotted() const { return m_dotted; }
    void setDotted(bool on);
    bool triplet() const { return m_triplet; }
    void setTriplet(bool on);
    int accidental() const { return m_accidental; }
    void setAccidental(int a);
    bool keyboard() const { return m_keyboard; }
    void setKeyboard(bool on);
    bool allTracks() const { return m_all; }
    void setAllTracks(bool on);
    bool wholeSong() const { return m_song; }
    void setWholeSong(bool on);
    int staves() const { return m_staves; }
    void setStaves(int s);
    int smallest() const { return m_smallest; }
    void setSmallest(int s);
    bool hasInstrument() const { return !m_engraver.score().parts.empty(); }
    QString headerText() const;
    int selected() const { return int(m_selection.size()); }
    int marks() const;
    int scaleRoot() const;
    int scaleIndex() const;
    QStringList rootNames() const;
    QStringList scaleNames() const;
    QRectF cursor() const { return m_cursor; }

    Q_INVOKABLE void setScale(int root, int scale);
    Q_INVOKABLE void setLoudness(double velocity);      // of the selected notes
    Q_INVOKABLE void toggleMark(int mark);              // on the selected notes
    Q_INVOKABLE void slur();                            // the selected notes in one breath, or each on its own again
    Q_INVOKABLE void swell(int way);                    // louder and louder (1), softer and softer (-1), from the first to the last
    void show(bool chords, bool sections, Engraver::Names names);
    void setWritten(int semitones);                     // the selected track, for a player who does not hear what is written
    void setWords(bool on);                             // the lyrics, under the notes of the track that sings
    Q_INVOKABLE void showViewMenu();                    // what is written besides the notes
    Q_INVOKABLE void showFileMenu();
    Q_INVOKABLE void zoomToFit() override;
    bool exportPdf(const QString& path, QString* error);
    bool exportXml(const QString& path, QString* error);

    // For the tests: where something is, in the content
    const Engraver& engraver() const { return m_engraver; }
    QPointF contentOf(int page, const QPointF& spaces) const;

signals:
    void toolsChanged();
    void optionsChanged();
    void scoreChanged();
    void selectionChanged();
    void cursorMoved();

protected:
    void paintCanvas(QPainter& p, const QRect& vis) override;
    void canvasPress(QMouseEvent*) override;
    void canvasMove(QMouseEvent*) override;
    void canvasRelease(QMouseEvent*) override;
    void canvasHoverLeave() override;
    QString canvasHint(const QPointF& pos, QRectF* part) const override;
    void keyPressEvent(QKeyEvent*) override;
    double* zoomValue(Qt::Orientation o) override { return o == Qt::Horizontal ? &m_px : nullptr; }
    std::pair<double, double> zoomRange(Qt::Orientation) const override { return { 3.5, 20 }; }
    double zoomDefault(Qt::Orientation) const override { return 7.5; }
    void zoomed(Qt::Orientation) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;
    void componentComplete() override;
    void geometryChange(const QRectF& n, const QRectF& o) override;

private:
    enum class Drag { None, Notes, Box, Erase };
    struct Picked { Source source; Note note; int track; int line; int tick; };
    void rebuild();
    void follow();              // the playhead
    Score readScore(bool song) const;
    Heading heading() const;
    double space() const { return m_px / m_engraver.density(); }     // pixels
    QPointF pageCorner(int page) const;
    QPointF onPage(const QPointF& content, int* page) const;
    int valueTicks() const { return Value { m_duration, m_dotted ? 1 : 0, m_triplet }.ticks(); }
    int grid() const;
    int snapped(const Engraver::Place& place) const;        // tick of the score
    int keyFor(const Engraver::Place& place) const;
    int keyAt(int part, int staff, int line, int accidental) const;
    // Writes a note; `with`: in another voice, without shortening what is already there
    bool writeNote(int track, int part, int staff, int tick, int key, bool with, const QString& label, float velocity = 0.8f);
    int clipFor(int track, int tick);                       // tick of the score; made where there is none
    void edit(const QString& label, const std::function<bool(Project&)>& fn);   // fn: true when something changed
    void eachSelected(Project& p, const std::function<void(Note&, const Clip&)>& fn);
    std::vector<Picked> picked() const;
    void select(std::set<Source> s);
    void removeSelected(const QString& label);
    void moveSelected(int semitones);
    void lengthenSelected();
    void paste(const std::vector<Picked>& notes, int tick);
    void hear(int track, int key);
    bool typeLetter(QKeyEvent* e);
    void enter(int part, int key, bool chord, float velocity);       // at the caret, which goes on
    int currentPart() const;
    const Part& partOf(int track) const;
    void played(int track, int key, float velocity);                // on a MIDI keyboard
    void showCaret();

    Engraver m_engraver;
    double m_px = 7.5, m_before = 7.5;      // pixels to a staff space
    int m_duration = 4;
    bool m_dotted = false, m_triplet = false, m_keyboard = false, m_all = false, m_song = false, m_fitted = false;
    bool m_chords = false, m_sections = true, m_words = true;
    Engraver::Names m_names = Engraver::Names::None;
    int m_accidental = 0, m_staves = 0, m_smallest = 1;
    std::set<Source> m_selection;
    Drag m_drag = Drag::None;
    Engraver::Place m_pressed, m_hover;
    std::vector<Picked> m_originals;
    std::set<Source> m_boxBase;
    QPointF m_pressPos, m_mousePos;
    int m_lastLines = 0, m_lastTicks = 0;
    bool m_changed = false, m_stale = false;
    int m_caret = 0;                        // tick of the score where the keyboard writes
    int m_lastKey = 65;
    QElapsedTimer m_playedAt;               // the last key of a MIDI keyboard
    QRectF m_cursor;
    int m_played = -1;
    std::set<Source> m_sounding;
};

// One sign of music, for the buttons
class MusicSign : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(int code MEMBER m_code NOTIFY changed)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)
    Q_PROPERTY(double size MEMBER m_size NOTIFY changed)        // pixels to a staff space
public:
    explicit MusicSign(QQuickItem* parent = nullptr);
    void paint(QPainter* p) override;
signals:
    void changed();
private:
    int m_code = 0;
    QColor m_color;
    double m_size = 4;
};

} // namespace halfstar::score

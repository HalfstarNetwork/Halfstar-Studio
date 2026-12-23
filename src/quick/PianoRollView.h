#pragma once
// Piano roll (Qt Quick): the notes of the selected track on the section shown by the
// Sequencer, with the keyboard pinned to the left and the bars at the top; VelocityView
// is the velocity lane below it. Horizontal positions are ticks of the section.
#include "CanvasItem.h"
#include "core/Project.h"

#include <QElapsedTimer>
#include <functional>
#include <set>

namespace halfstar {

class PianoRollView : public CanvasItem {
    Q_OBJECT
    Q_PROPERTY(int snapIndex READ snapIndex WRITE setSnapIndex NOTIFY optionsChanged)
    Q_PROPERTY(bool slideMode READ slideMode WRITE setSlideMode NOTIFY optionsChanged)
    Q_PROPERTY(bool snapToScale READ snapToScale WRITE setSnapToScale NOTIFY optionsChanged)
    Q_PROPERTY(int chordMode READ chordMode WRITE setChordMode NOTIFY optionsChanged)
    Q_PROPERTY(bool ghostNotes READ ghostNotes WRITE setGhostNotes NOTIFY optionsChanged)
    Q_PROPERTY(bool showChords READ showChords WRITE setShowChords NOTIFY optionsChanged)     // their names, above the notes
    Q_PROPERTY(QStringList snapNames READ snapNames CONSTANT)
    Q_PROPERTY(QStringList rootNames READ rootNames CONSTANT)
    Q_PROPERTY(QStringList scaleNames READ scaleNames CONSTANT)
    Q_PROPERTY(QStringList chordNames READ chordNames CONSTANT)
    Q_PROPERTY(int scaleRoot READ scaleRoot NOTIFY headerChanged)
    Q_PROPERTY(int scaleIndex READ scaleIndex NOTIFY headerChanged)
    Q_PROPERTY(QString headerText READ headerText NOTIFY headerChanged)
    Q_PROPERTY(bool hasClip READ hasClip NOTIFY headerChanged)
    Q_PROPERTY(bool hasInstrument READ hasInstrument NOTIFY headerChanged)
    Q_PROPERTY(bool repeats READ repeats NOTIFY headerChanged)   // the pattern is shorter than what is shown
    Q_PROPERTY(int keysWidth READ keysWidth CONSTANT)
public:
    explicit PianoRollView(QQuickItem* parent = nullptr);
    QSize contentSize() const override;

    double keyHeight = 17;                  // follows the vertical zoom
    int keyH() const { return int(std::round(keyHeight)); }
    static constexpr int KEYS_W = 60;
    static constexpr int RULER_H = 24;
    double pxPerTick = 0.5;
    std::set<int> selection;    // indices into the clip's note list
    int lastLength = TICKS_PER_STEP * 2;

    int tickAt(double x) const { return int((x - KEYS_W) / pxPerTick); }
    int keyAt(double y) const { return 127 - int((y - RULER_H) / keyH()); }
    double xOf(int tick) const { return KEYS_W + tick * pxPerTick; }
    double noteX(const Note& n) const;     // left edge of a note, far away when it is not in the section
    double yOf(int key) const { return RULER_H + (127 - key) * keyH(); }
    int keysWidth() const { return KEYS_W; }

    int snapIndex() const { return m_snapIndex; }
    void setSnapIndex(int i);
    int snapTicks() const;
    int snap(int tick) const;
    int snapKey(int key) const;
    bool slideMode() const { return m_slideMode; }
    void setSlideMode(bool on);
    bool snapToScale() const { return m_snapToScale; }
    void setSnapToScale(bool on);
    bool ghostNotes() const { return m_ghostNotes; }
    void setGhostNotes(bool on);
    bool showChords() const { return m_showChords; }
    void setShowChords(bool on);
    int chordMode() const { return m_chordMode; }
    void setChordMode(int c);
    QStringList snapNames() const;
    QStringList rootNames() const;
    QStringList scaleNames() const;
    QStringList chordNames() const;
    int scaleRoot() const;
    int scaleIndex() const;
    QString headerText() const;
    bool hasClip() const;
    bool hasInstrument() const;
    bool repeats() const;

    Q_INVOKABLE void setScale(int root, int scale);
    int leftMargin() const override { return KEYS_W; }
    int topMargin() const override { return RULER_H; }
    Q_INVOKABLE void zoomToFit() override;
    Q_INVOKABLE void writeRepeats();
    Q_INVOKABLE void showToolsMenu();
    // On the selected notes, or on all of them
    Q_INVOKABLE void splitAtPlayhead();
    Q_INVOKABLE void joinNotes();
    Q_INVOKABLE void toggleMute();
    void setTurn(int every, int turn);          // of the selected notes, see core/Turns.h
    Q_INVOKABLE void ensureVisibleKey(int key);
    void goToNote(int way);     // 1: the next one, -1: the one before
    void centerOnNotes();   // or around middle C for an empty clip

    // Runs fn on the selected notes (or all notes when nothing is selected)
    void notesEdited();         // tells the others, and keeps our selection
    void editNotes(const QString& label, const std::function<void(std::vector<Note>&)>& fn);
    void importNotes(int formatIndex);
    void exportNotes(int formatIndex);

signals:
    void optionsChanged();
    void headerChanged();
    void selectionChanged();

protected:
    void paintCanvas(QPainter& p, const QRect& vis) override;
    void canvasPress(QMouseEvent*) override;
    Qt::Orientations dragScrolls() const override;
    void canvasMove(QMouseEvent*) override;
    std::optional<cursors::Kind> cursorAt(const QPointF& pos, Qt::KeyboardModifiers mods) const override;
    void canvasRelease(QMouseEvent*) override;
    void canvasDoubleClick(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void hoverEnterEvent(QHoverEvent*) override;
    double* zoomValue(Qt::Orientation o) override { return o == Qt::Horizontal ? &pxPerTick : &keyHeight; }
    std::pair<double, double> zoomRange(Qt::Orientation o) const override { return o == Qt::Horizontal ? std::pair(0.08, 4.0) : std::pair(7.0, 44.0); }
    double zoomDefault(Qt::Orientation o) const override { return o == Qt::Horizontal ? 0.5 : 17.0; }
    void zoomed(Qt::Orientation) override;
    double playheadContentX() const override;
    void componentComplete() override;
    void geometryChange(const QRectF& n, const QRectF& o) override;

private:
    bool m_ownEdit = false;
    enum class Drag { None, Move, Resize, ResizeLeft, Select, Erase, Keyboard, Seek };
    void refresh() { update(); emit selectionChanged(); }
    int noteAt(const QPointF& p, int* edge = nullptr) const;   // edge: -1 on the left one, 1 on the right one
    void change(const QString& label, const std::function<bool(std::vector<Note>&)>& fn);
    int moved(int key, int semitones) const;     // in the scale when notes have to stay in it
    int movedTogether(const std::vector<Note>& from, int semitones) const;
    std::vector<Note>* notes();
    void follow();
    void fitSection();
    void seekTo(double x);
    void shiftNotes(std::vector<Note>& list, const std::vector<Note>& from, int shift) const;
    int m_clip = 0, m_length = 0;   // what was shown last
    void preview(int key, bool on);
    int m_snapIndex = 2;
    bool m_slideMode = false;
    bool m_snapToScale = false;
    bool m_ghostNotes = true;
    bool m_showChords = true;
    int m_chordMode = -1;
    bool m_centerPending = false;
    double m_fitted = 0;            // the zoom that shows the whole section: it goes with the window until another one is chosen
    Drag m_drag = Drag::None;
    QPointF m_pressPos, m_curPos;
    int m_pressTick = 0, m_pressKey = 0;
    std::vector<Note> m_origNotes;
    int m_unpick = -1;              // clicked with Ctrl: leaves the selection if it is not dragged
    bool m_copies = false;          // dragged with Ctrl: a copy moves
    QElapsedTimer m_drawn;          // since a note was drawn
    int m_previewKey = -1, m_previewTrack = 0;       // the key that is heard, and where it began
    bool m_changed = false;
};

class VelocityView : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(halfstar::PianoRollView* roll READ roll WRITE setRoll NOTIFY rollChanged)
public:
    explicit VelocityView(QQuickItem* parent = nullptr);
    PianoRollView* roll() const { return m_roll; }
    void setRoll(PianoRollView* r);
    void paint(QPainter* p) override;
signals:
    void rollChanged();
protected:
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void hoverEnterEvent(QHoverEvent*) override;
private:
    static constexpr int MODES = 4;         // 0 velocity, 1 chance, 2 pan, 3 fine
    static QString modeName(int mode);
    bool centred() const { return m_mode >= 2; }    // the middle changes nothing
    void edit(QPointF p, bool reset = false);
    QRectF modeRect(int i) const;
    void line(QPointF from, QPointF to);
    float valueAt(double y) const;          // -1..1 in the modes that have a middle
    void set(Note& n, float v) const;
    void say(const Note& n) const;
    std::vector<Note> m_before;     // while a line is drawn (Shift)
    QPointF m_from, m_to;
    bool m_line = false;
    int m_mode = 0;
    PianoRollView* m_roll = nullptr;
    bool m_changed = false;
};

} // namespace halfstar

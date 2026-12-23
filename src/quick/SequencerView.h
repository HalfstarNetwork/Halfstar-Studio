#pragma once
// Step sequencer (Qt Quick): one row per instrument track over the loop
// section, track headers pinned on the left. Clicking a step writes into the
// track's clip under the loop section (a clip is created when there is none).
#include "CanvasItem.h"
#include "TrackReorder.h"

#include "core/Project.h"

#include <functional>
#include <vector>

namespace halfstar {

class SequencerView : public CanvasItem {
    Q_OBJECT
    Q_PROPERTY(double swing READ swing NOTIFY sectionChanged)
    Q_PROPERTY(bool hasGrooves READ hasGrooves CONSTANT)
    Q_PROPERTY(bool empty READ empty NOTIFY sectionChanged)
public:
    explicit SequencerView(QQuickItem* parent = nullptr);
    static constexpr int HEADER_W = 236;
    double rowHeight = 34;                  // follows the vertical zoom
    int rowH() const { return int(std::round(rowHeight)); }
    static constexpr int RULER_H = 24;
    static constexpr int GROUP_GAP = 5;   // extra space every beat
    static constexpr int BAR_GAP = 10;    // extra space every bar
    // Steps grow to use the width of the view, down to a size that is still easy to click
    static constexpr int MIN_STEP_W = 22, MAX_STEP_W = 52;
    int stepW() const;
    double stepX(int s) const { return HEADER_W + 10 + s * stepW() + (s / beatSteps()) * GROUP_GAP + (s / barSteps()) * BAR_GAP; }
    static int beatSteps();                  // 4 in 4/4, 6 in 6/8
    static int barSteps();

    int leftMargin() const override { return HEADER_W; }
    int topMargin() const override { return RULER_H; }
    QSize contentSize() const override;
    double swing() const;
    bool hasGrooves() const;
    bool empty() const { return m_rows.empty(); }

    Q_INVOKABLE void setSwing(double v, bool commit);
    Q_INVOKABLE void showGrooveMenu();       // drum grooves by style (Grooves plugin)
    Q_INVOKABLE void clearSection();         // empties every row of the section
    Q_INVOKABLE void addSampleTracks(const QStringList& files);
    // Drag and drop from the Browser (sounds, instruments): a row = replace, below = new track
    Q_INVOKABLE void dragHover(qreal viewX, qreal viewY, bool active);
    Q_INVOKABLE void dropItems(const QStringList& items, qreal viewX, qreal viewY);

    // Steps of the row being edited, for the graph below. False when there is no note there.
    int currentKey() const;                  // the note of its pad, -1 for a track with one row
    int steps() const;
    int stepAt(double x) const;
    bool readStep(int track, int step, Note* out) const;
    bool editStep(int track, int step, const std::function<void(Note&)>& fn);

signals:
    void stepsEdited();
    void sectionChanged();

protected:
    double* zoomValue(Qt::Orientation o) override { return o == Qt::Vertical ? &rowHeight : nullptr; }
    std::pair<double, double> zoomRange(Qt::Orientation) const override { return { 26, 80 }; }
    double zoomDefault(Qt::Orientation) const override { return 34; }
    void zoomed(Qt::Orientation) override;
    void geometryChange(const QRectF& n, const QRectF& o) override { CanvasItem::geometryChange(n, o); contentChanged(); }
    void paintCanvas(QPainter& p, const QRect& vis) override;
    void canvasPress(QMouseEvent*) override;
    void canvasMove(QMouseEvent*) override;
    std::optional<cursors::Kind> cursorAt(const QPointF& pos, Qt::KeyboardModifiers mods) const override;
    Qt::Orientations dragScrolls() const override;
    QString canvasHint(const QPointF& pos, QRectF* part) const override;
    void canvasRelease(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void canvasHoverLeave() override { if (m_hoverAdd) { m_hoverAdd = false; update(); } }
    void canvasDoubleClick(QMouseEvent*) override;
    bool canvasWheel(QWheelEvent*) override;

private:
    void reload();
    int m_playStep = -1;
    int playStep() const;
    int rowAt(double y) const;
    bool setStep(int row, int step, bool on);
    void paintHeaders(QPainter& p);
    // A row is a track, or one pad of a track of drum pads
    struct Line { int track = 0; int key = -1; bool first = true; };     // key -1: whatever the note
    std::vector<Line> m_rows;
    static bool plays(const Line& l, const Note& n) { return l.key < 0 || n.key == l.key; }
    bool current(const Line& l) const;       // the row being edited
    void pick(const Line& l);
    float* knobValue(int track, int key, int which) const;      // pan or volume, of the track or of its pad
    std::vector<TrackReorder::Slot> trackPlaces() const;
    TrackReorder m_reorder;
    int dropTarget(qreal contentY) const;   // row, -2 = new track, -1 = none
    int m_dropRow = -1;
    // The step the keyboard is on, in the row being edited; shown once an arrow was used
    int m_cursor = 0;
    bool m_cursorShown = false;
    void tellCursor();
    bool m_hoverAdd = false;
    int m_paintRow = -1;
    int m_paintState = -1, m_paintStep = -1;   // -1 not dragging, 0/1 state being painted
    bool m_changed = false;
    // Volume and pan knobs in the track headers
    QRectF knobRect(int row, int which) const;   // 0 = pan, 1 = volume
    int knobAt(const QPointF& pos, int* row) const;
    int m_knobTrack = 0, m_knobKey = -1, m_knob = -1;
    double m_knobY = 0;
    float m_knobStart = 0;
};

} // namespace halfstar

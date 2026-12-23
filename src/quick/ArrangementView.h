#pragma once
// Arrangement (Qt Quick): one lane per track with its automation lanes below,
// clips on the timeline, the ruler with the playhead and the loop section.
// Track headers are pinned on the left, the ruler at the top.
#include "CanvasItem.h"
#include <QElapsedTimer>
#include "TrackReorder.h"
#include "core/ClipEditing.h"
#include "core/Project.h"

#include <functional>
#include <vector>

class QMenu;

namespace halfstar {

struct ArrangementStyle;

class ArrangementView : public CanvasItem {
    Q_OBJECT
    Q_PROPERTY(int tool READ toolIndex WRITE setTool NOTIFY toolChanged)
    Q_PROPERTY(int snapChoice READ snapChoice WRITE setSnapChoice NOTIFY snapChanged)      // in ticks, as if the song were in 4/4
    Q_PROPERTY(bool follow READ follow WRITE setFollow NOTIFY followChanged)   // scrolls with the playhead
    Q_PROPERTY(bool looping READ looping WRITE setLooping NOTIFY loopingChanged)
public:
    explicit ArrangementView(QQuickItem* parent = nullptr);
    QSize contentSize() const override;

    static constexpr int HEADER_W = 210;
    static constexpr int SECTION_H = 18;    // song sections, at the top of the ruler
    static constexpr int RULER_H = SECTION_H + 28;
    // Heights follow the vertical zoom
    double laneScale = 1.0;
    static constexpr int FADER_MIN_H = 48;  // tracks at least this high show their fader
    int laneH() const { return int(std::round(52 * laneScale)); }
    int autoH() const { return int(std::round(46 * laneScale)); }
    double pxPerTick = 0.12;

    double xOf(double tick) const { return HEADER_W + tick * pxPerTick; }
    double tickAt(double x) const { return (x - HEADER_W) / pxPerTick; }

    struct Row { int track; QString param; double y; int h; };
    void rebuildRows();

    enum class Tool { Select, Pencil, Scissors, Eraser };
    int toolIndex() const { return int(m_tool); }
    void setTool(int t);
    int snapChoice() const { return m_snap; }
    void setSnapChoice(int s);
    int snapTicks() const;
    int snap(double tick) const;
    bool looping() const { return m_looping; }
    void setLooping(bool on);
    bool follow() const { return m_follow; }
    void setFollow(bool on);

    int leftMargin() const override { return HEADER_W; }
    int topMargin() const override { return headH(); }
    // The ruler, and the words of the song under it when they are timed (ArrangementLyrics.cpp)
    static constexpr int LYRICS_H = 20;
    int headH() const { return RULER_H + (m_lyrics ? LYRICS_H : 0); }
    Q_INVOKABLE void zoomToFit() override;
    Q_INVOKABLE void zoomToSelection();
    Q_INVOKABLE void deleteAndClose();
    Q_INVOKABLE void dropFiles(const QStringList& urls, qreal viewX, qreal viewY);
    // Browser drag and drop: sounds become clips on audio tracks (or a new audio track),
    // replace the sound of an instrument track; instruments replace / create an instrument track
    Q_INVOKABLE void dragHover(qreal viewX, qreal viewY, bool active);
    Q_INVOKABLE void dropItems(const QStringList& items, qreal viewX, qreal viewY);

    // Song sections (Intro, Verse, Drop...) and whole-song edits of the loop section
    Q_INVOKABLE void showSectionMenu();
    Q_INVOKABLE void addSection(int tick, const QString& name);
    Q_INVOKABLE void duplicateSection();

    // Edits of the picked clips (toolbar, menus, keys)
    Q_INVOKABLE void duplicateSelected(bool linked);
    Q_INVOKABLE void deleteSelected();
    Q_INVOKABLE void copySelected(bool cut);
    Q_INVOKABLE void paste();
    Q_INVOKABLE void splitAtPlayhead();
    Q_INVOKABLE void toggleMute();
    Q_INVOKABLE void selectAll();
    void nudge(int ticks);
    void goToClip(int along, int down);     // the next one on its track, or on the nearest track: -1, 0 or 1
    const std::vector<Row>& rows() const { return m_rows; }

signals:
    void toolChanged();
    void snapChanged();
    void loopingChanged();
    void followChanged();

protected:
    void paintCanvas(QPainter& p, const QRect& vis) override;
    void canvasPress(QMouseEvent*) override;
    void canvasMove(QMouseEvent*) override;
    std::optional<cursors::Kind> cursorAt(const QPointF& pos, Qt::KeyboardModifiers mods) const override;
    QString canvasHint(const QPointF& pos, QRectF* part) const override;
    Qt::Orientations dragScrolls() const override;
    void canvasRelease(QMouseEvent*) override;
    void canvasDoubleClick(QMouseEvent*) override;
    void canvasHoverLeave() override { if (m_hoverAdd) { m_hoverAdd = false; update(); } }
    void canvasContextMenu(const QPoint& contentPos, const QPoint& globalPos) override;
    double* zoomValue(Qt::Orientation o) override { return o == Qt::Horizontal ? &pxPerTick : &laneScale; }
    std::pair<double, double> zoomRange(Qt::Orientation o) const override { return o == Qt::Horizontal ? std::pair(0.02, 1.5) : std::pair(0.5, 4.0); }
    double zoomDefault(Qt::Orientation o) const override { return o == Qt::Horizontal ? 0.12 : 1.0; }
    void zoomed(Qt::Orientation) override;
    double playheadContentX() const override;
    void keyPressEvent(QKeyEvent*) override;

private:
    enum class Drag { None, Move, Resize, Trim, FadeIn, FadeOut, Band, Seek, Loop, AutoPoint, AutoBend, Warp, Words, StretchEnd, StretchStart, Slip };
    void syncLooping();
    void followPlayhead();
    bool m_follow = true;
    int rowAt(double y) const;
    int rowOfClip(const Clip& c) const;
    int clipAt(const QPointF& p, bool* nearRight = nullptr, bool* nearLeft = nullptr) const;
    bool m_copying = false;                 // what is dragged is a copy
    int fadeHandleAt(const Clip& c, const QPointF& pt) const;
    int warpPointAt(const Clip& c, const QPointF& pt) const;    // -1: none
    // Automation: the point under the mouse, or the handle that bends the way to the next one (-1: none)
    int pointAt(const Clip& c, const QPointF& pt) const;
    int bendAt(const Clip& c, const QPointF& pt) const;
    bool onLine(const Clip& c, const QPointF& pt) const;
    int magnet(double tick) const;      // the grid line nearby, or the tick itself
    void editPoint(int clip, int point, const QString& label, const std::function<void(std::vector<AutoPoint>&, size_t)>& fn);
    void fillPointMenu(QMenu* menu, int clip, int point);
    void drawPointValue(QPainter& p, const Clip& c, size_t point) const;
    QRectF clipRect(const Clip& c) const;
    int sourceLengthTicks(const Clip& c) const;
    // Of the song being drawn: looking for each one again would take longer than drawing it
    QHash<int, std::pair<const Pattern*, int>> m_patterns;      // and how many clips play it
    void drawClip(QPainter& p, const ArrangementStyle& style, const Clip& c, bool selected, const QRect& vis);
    QRectF toggleRect(const Row& row, int which, double x) const { return QRectF(x + HEADER_W - 49 + which * 21, row.y + (row.h >= FADER_MIN_H ? 7.0 : (row.h - 18) / 2.0), 19, 17); } // 0 = mute, 1 = solo, -1 = record
    bool onToggle(const Row& row, const QPointF& pt) const;
    void drawTempos(QPainter& p, const QRect& vis);
    void fillTempoMenu(QMenu* menu, int tick);      // tick: the start of a bar
    void editTempo(const QString& label, const std::function<void(Project&)>& fn);
    void drawSections(QPainter& p, const QRect& vis);
    // Words of the song
    bool inLyrics(const QPointF& pt) const { return m_lyrics && pt.x() > scrollX + HEADER_W && pt.y() >= scrollY + RULER_H && pt.y() < scrollY + headH(); }
    int wordsAt(double x) const;        // the line sung there, -1: none
    void drawLyrics(QPainter& p, const QRect& vis);
    void pressLyrics(QMouseEvent* e);
    void moveLyrics(QMouseEvent* e);
    void lyricsMenu(double x, const QPoint& globalPos);
    void sectionContextMenu(int tick, const QPoint& globalPos);
    void fillSectionNames(QMenu* menu, const std::function<void(const QString&)>& pick);
    void editTime(const QString& label, const std::function<void(Project&)>& fn);
    void drawGroupLane(QPainter& p, const Row& row, const QRect& vis);
    void drawRecording(QPainter& p, const ArrangementStyle& style, const Row& row, const QRect& vis);
    QElapsedTimer m_drawnAt;      // the clip that is being recorded
    void drawHeader(QPainter& p, const ArrangementStyle& style, const Row& row, double x);
    void editSelection(const QString& label, const std::function<clips::Ids(Project&, const clips::Ids&)>& fn);
    void addAutomationLane(int trackId, const QPoint& globalPos);
    std::vector<Row> m_rows;
    std::vector<TrackReorder::Slot> trackPlaces() const;
    TrackReorder m_reorder;
    struct { bool on = false; double px = 0, now = 0, x = 0, y = 0; } m_zoomedFrom;
    int m_dropRow = -1;         // row index, -2 = new track, -1 = none
    bool m_hoverAdd = false;
    static constexpr int ADD_H = 36;
    double rowsBottom() const { return m_rows.empty() ? headH() : m_rows.back().y + m_rows.back().h; }
    Tool m_tool = Tool::Pencil;
    int m_snap = TICKS_PER_BAR;
    bool m_looping = false;
    Drag m_drag = Drag::None;
    int m_dragClip = -1;
    int m_dragPoint = -1;       // of an automation clip or a sound; Drag::Words: the line
    bool m_lyrics = false;
    QPointF m_pressPos;
    Clip m_orig;
    std::vector<Clip> m_origs;       // every clip being dragged, as it was
    std::vector<Pattern> m_origNotes;   // and its notes, when it is stretched
    std::set<int> m_bandStart;
    QPointF m_bandPos;
    int m_hoverClip = -1;
    clips::Clipboard m_clipboard;
    int m_loopAnchor = 0;
    bool m_changed = false;
};

} // namespace halfstar

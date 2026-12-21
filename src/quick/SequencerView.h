#pragma once
// Step sequencer (Qt Quick): one row per instrument track over the loop
// section, track headers pinned on the left. Clicking a step writes into the
// track's clip under the loop section (a clip is created when there is none).
#include "CanvasItem.h"

#include <vector>

namespace halfstar {

class SequencerView : public CanvasItem {
    Q_OBJECT
    Q_PROPERTY(QString sectionText READ sectionText NOTIFY sectionChanged)
    Q_PROPERTY(int lengthBars READ lengthBars NOTIFY sectionChanged)
    Q_PROPERTY(double swing READ swing NOTIFY sectionChanged)
    Q_PROPERTY(bool empty READ empty NOTIFY sectionChanged)
public:
    explicit SequencerView(QQuickItem* parent = nullptr);
    static constexpr int HEADER_W = 200;
    static constexpr int ROW_H = 32;
    static constexpr int RULER_H = 24;
    static constexpr int STEP_W = 22;
    static constexpr int GROUP_GAP = 5;   // extra space every beat
    static constexpr int BAR_GAP = 10;    // extra space every bar
    static double stepX(int s) { return HEADER_W + 10 + s * STEP_W + (s / 4) * GROUP_GAP + (s / 16) * BAR_GAP; }

    QSize contentSize() const override;
    QString sectionText() const;
    int lengthBars() const;
    double swing() const;
    bool empty() const { return m_tracks.empty(); }

    Q_INVOKABLE void moveSection(int dir);
    Q_INVOKABLE void setLengthBars(int bars);
    Q_INVOKABLE void setSwing(double v, bool commit);
    Q_INVOKABLE void addSampleTracks(const QStringList& files);
    // Drag and drop from the Browser (sounds, instruments): a row = replace, below = new track
    Q_INVOKABLE void dragHover(qreal viewX, qreal viewY, bool active);
    Q_INVOKABLE void dropItems(const QStringList& items, qreal viewX, qreal viewY);

signals:
    void sectionChanged();

protected:
    void paintCanvas(QPainter& p, const QRect& vis) override;
    void canvasPress(QMouseEvent*) override;
    void canvasMove(QMouseEvent*) override;
    void canvasRelease(QMouseEvent*) override;
    void canvasHoverLeave() override { if (m_hoverAdd) { m_hoverAdd = false; update(); } }
    void canvasDoubleClick(QMouseEvent*) override;
    bool canvasWheel(QWheelEvent*) override;

private:
    void reload();
    int steps() const;
    int stepAt(double x) const;
    int rowAt(double y) const;
    bool setStep(int row, int step, bool on);
    void paintHeaders(QPainter& p);
    std::vector<int> m_tracks;
    int dropTarget(qreal contentY) const;   // row, -2 = new track, -1 = none
    int m_dropRow = -1;
    bool m_hoverAdd = false;
    int m_paintRow = -1;
    int m_paintState = -1;   // -1 not dragging, 0/1 state being painted
    bool m_changed = false;
};

} // namespace halfstar

#pragma once
// Step sequencer: one row per instrument track, over the loop section.
// Clicking a step writes into the track's clip under the loop section (a clip
// is created when there is none; linked copies follow).
#include <QWidget>
#include <vector>

class QComboBox;
class QLabel;
class QScrollArea;
class QVBoxLayout;

namespace halfstar {

class Knob;

class StepGrid : public QWidget {
    Q_OBJECT
public:
    explicit StepGrid(QWidget* parent = nullptr);
    void setTracks(const std::vector<int>& ids);
    QSize sizeHint() const override;
    static constexpr int ROW_H = 30;
    static constexpr int RULER_H = 22;
    static constexpr int STEP_W = 22;
    static constexpr int GROUP_GAP = 5;   // extra space every beat
    static constexpr int BAR_GAP = 10;    // extra space every bar
    static double stepX(int s) { return 6 + s * STEP_W + (s / 4) * GROUP_GAP + (s / 16) * BAR_GAP; }

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;

private:
    int steps() const;
    int stepAt(int x) const;
    int rowAt(int y) const;
    // Writes or erases the step; returns false if nothing changed
    bool setStep(int row, int step, bool on);
    std::vector<int> m_tracks;
    int m_paintRow = -1;
    int m_paintState = -1; // -1: not dragging, 0/1: state being painted
    bool m_changed = false;
};

class SequencerPanel : public QWidget {
    Q_OBJECT
public:
    explicit SequencerPanel(QWidget* parent = nullptr);
    void rebuild();

protected:
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;

private:
    void refreshSection();
    QWidget* makeHeader(int trackId);
    QLabel* m_section;
    QComboBox* m_length;
    Knob* m_swing;
    QScrollArea* m_scroll;
    QScrollArea* m_gridScroll;
    QWidget* m_headers;
    QVBoxLayout* m_headersLayout;
    StepGrid* m_grid;
    std::vector<int> m_rowIds;
};

} // namespace halfstar

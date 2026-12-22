// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// The grid of the Live tab: a column per track, a row per scene. A click launches a clip, or the
// whole row, on the next bar
#include "audio/AudioEngine.h"
#include "core/Live.h"
#include "quick/CanvasItem.h"

#include <map>

namespace halfstar {

class LiveView : public CanvasItem {
    Q_OBJECT
    Q_PROPERTY(bool live READ live NOTIFY stateChanged)         // clips are played instead of the song
    Q_PROPERTY(bool canKeep READ canKeep NOTIFY stateChanged)   // something was played
    Q_PROPERTY(bool empty READ empty NOTIFY contentsChanged)
    Q_PROPERTY(int grid READ grid WRITE setGrid NOTIFY gridChanged)     // index in gridNames
    Q_PROPERTY(QStringList gridNames READ gridNames CONSTANT)
public:
    explicit LiveView(QQuickItem* parent = nullptr);
    static constexpr int SCENE_W = 150, HEAD_H = 34, GAP = 6;

    bool live() const { return m_live; }
    bool canKeep() const;
    bool empty() const { return m_scenes.empty() || m_tracks.empty(); }
    int grid() const { return m_grid; }
    void setGrid(int g);
    QStringList gridNames() const;

    Q_INVOKABLE void stopAll();         // the clips fall silent, one bar later
    Q_INVOKABLE void backToSong();
    Q_INVOKABLE void keep();            // what was played, at the end of the Arrangement
    void launchScene(int row);
    void launchCell(int row, int column);       // again: stops it
    static void launchParam(const QString& param);      // from a pad, even when the tab is closed

    QSize contentSize() const override;
    int leftMargin() const override { return SCENE_W; }
    int topMargin() const override { return HEAD_H; }
    QRectF cell(int row, int column) const;
    int clip(int row, int column) const { return m_clips[size_t(row)][size_t(column)]; }
    int rows() const { return int(m_scenes.size()); }
    int columns() const { return int(m_tracks.size()); }

signals:
    void stateChanged();
    void contentsChanged();
    void gridChanged();

protected:
    void paintCanvas(QPainter& p, const QRect& vis) override;
    void canvasPress(QMouseEvent*) override;
    void canvasMove(QMouseEvent*) override;
    void canvasHoverLeave() override { if (m_hover != QPoint(-1, -1)) { m_hover = { -1, -1 }; update(); } }
    void canvasContextMenu(const QPoint& contentPos, const QPoint& globalPos) override;
    QString canvasHint(const QPointF& pos, QRectF* part) const override;
    double* zoomValue(Qt::Orientation o) override { return o == Qt::Horizontal ? &m_width : &m_height; }
    std::pair<double, double> zoomRange(Qt::Orientation o) const override { return o == Qt::Horizontal ? std::pair(80.0, 320.0) : std::pair(34.0, 140.0); }
    double zoomDefault(Qt::Orientation o) const override { return o == Qt::Horizontal ? 132 : 62; }

private:
    void rebuild();
    void follow();              // what is played
    static int gridTicks(int grid);
    void learn(const QString& param);
    QPoint at(const QPointF& p) const;      // column and row; column -1: the scene; (-1, -1): nothing
    void drawCell(QPainter& p, const QRectF& r, int row, int column);

    double m_width = 132, m_height = 62;
    int m_grid = 1;
    std::vector<live::Scene> m_scenes;
    std::vector<int> m_tracks;
    std::vector<std::vector<int>> m_clips;      // by row, then column
    std::map<int, AudioEngine::Launched> m_state;
    bool m_live = false;
    double m_tick = 0;
    QPoint m_hover { -1, -1 };
};

} // namespace halfstar

#pragma once
// Under the Sequencer: one bar per step of the selected row, to draw its velocity, pitch, rolls or chance
#include "SequencerView.h"

namespace halfstar {

class StepGraph : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(halfstar::SequencerView* view READ view WRITE setView NOTIFY viewChanged)
    Q_PROPERTY(int mode READ mode WRITE setMode NOTIFY modeChanged)     // 0 velocity, 1 pitch, 2 roll, 3 chance
    Q_PROPERTY(int length READ length NOTIFY trackChanged)              // of the row, in steps; 0: no row
    Q_PROPERTY(int barSteps READ barSteps NOTIFY trackChanged)          // steps in a bar of the song
    Q_PROPERTY(QString track READ track NOTIFY trackChanged)
public:
    explicit StepGraph(QQuickItem* parent = nullptr);
    int barSteps() const;
    SequencerView* view() const { return m_view; }
    void setView(SequencerView* v);
    int mode() const { return m_mode; }
    void setMode(int m);
    QString track() const;
    void paint(QPainter* p) override;
    int length() const;
    Q_INVOKABLE void showLengthMenu();
    void setLength(int steps);
    void extendSection(int bars);
    Q_INVOKABLE void showToolsMenu();
signals:
    void viewChanged();
    void modeChanged();
    void trackChanged();
protected:
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent*) override;
private:
    void edit(const QPointF& pt, bool reset);
    double valueOf(const Note& n, int root) const;    // 0..1
    SequencerView* m_view = nullptr;
    int m_mode = 0;
    bool m_changed = false;
};

} // namespace halfstar

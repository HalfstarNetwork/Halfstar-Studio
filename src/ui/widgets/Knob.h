#pragma once
// Rotary knob. Can be bound to a project parameter (text id, see
// resolveParam): it then refreshes itself and offers automation.
#include "core/Params.h"
#include <QWidget>

namespace halfstar {

class Knob : public QWidget {
    Q_OBJECT
public:
    explicit Knob(QWidget* parent = nullptr);

    // Project-parameter mode
    void bind(const QString& paramId, const QString& label = {});
    QString paramId() const { return m_paramId; }

    // Standalone mode
    void setInfo(const ParamInfo& info, const QString& label);
    void setValue(float v, bool emitSignal = false);
    float value() const { return m_value; }

    void setColor(const QColor& c) { m_color = c; update(); }
    void setCompact(bool c) { m_compact = c; updateGeometry(); update(); }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

    void refresh(); // re-reads the value from the project

signals:
    void valueChanged(float v);
    void editingFinished();

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void contextMenuEvent(QContextMenuEvent*) override;

private:
    void setNorm(float n);
    float norm() const { return m_info.toNorm(m_value); }
    void writeToProject();

    QString m_paramId;
    ParamInfo m_info;
    QString m_label;
    float m_value = 0.f;
    QColor m_color;
    bool m_compact = false;
    bool m_dragging = false;
    QPoint m_lastPos;
    float m_dragNorm = 0.f;
};

} // namespace halfstar

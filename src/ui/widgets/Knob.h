#pragma once
// Bouton rotatif. Peut être lié à un paramètre du projet (identifiant texte,
// cf. resolveParam) : il se met alors à jour seul et gère l'automation.
#include "core/Params.h"
#include <QWidget>

namespace halfstar {

class Knob : public QWidget {
    Q_OBJECT
public:
    explicit Knob(QWidget* parent = nullptr);

    // Mode « paramètre du projet »
    void bind(const QString& paramId, const QString& label = {});
    QString paramId() const { return m_paramId; }

    // Mode autonome
    void setInfo(const ParamInfo& info, const QString& label);
    void setValue(float v, bool emitSignal = false);
    float value() const { return m_value; }

    void setColor(const QColor& c) { m_color = c; update(); }
    void setCompact(bool c) { m_compact = c; updateGeometry(); update(); }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

    void refresh(); // relit la valeur depuis le projet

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

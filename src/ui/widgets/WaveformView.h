#pragma once
#include "audio/Sample.h"
#include <QWidget>

namespace halfstar {

// Affiche la forme d'onde d'un sample, avec les points de découpe
class WaveformView : public QWidget {
    Q_OBJECT
public:
    explicit WaveformView(QWidget* parent = nullptr);
    void setSample(SamplePtr s) { m_sample = std::move(s); update(); }
    void setSlices(const std::vector<float>& s) { m_slices = s; update(); }
    void setStart(float f) { m_start = f; update(); }
    void setColor(const QColor& c) { m_color = c; update(); }
    QSize sizeHint() const override { return { 300, 90 }; }

signals:
    void sliceClicked(int index);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;

private:
    SamplePtr m_sample;
    std::vector<float> m_slices;
    float m_start = 0;
    QColor m_color;
};

} // namespace halfstar

#pragma once
// Two cycles of an LFO, with a dot where the song is
#include "CrispItem.h"

namespace halfstar {

class LfoItem : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(int lfo READ lfo WRITE setLfo NOTIFY lfoChanged)
public:
    explicit LfoItem(QQuickItem* parent = nullptr);
    int lfo() const { return m_lfo; }
    void setLfo(int id);
    void paint(QPainter* p) override;
signals:
    void lfoChanged();
private:
    void tick();
    int m_lfo = 0;
    std::vector<float> m_shown;     // settings that are drawn
    double m_at = -1;               // place in the two cycles (0..1), -1 when nothing plays
};

} // namespace halfstar

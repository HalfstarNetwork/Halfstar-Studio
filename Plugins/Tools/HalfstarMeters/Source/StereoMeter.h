#pragma once
// The stereo image: each sample is a point, the middle goes up, what is only on the sides lies down
#include "quick/CrispItem.h"

#include <QImage>

namespace halfstar {

class StereoMeter : public CrispItem {
    Q_OBJECT
    // -1: the two sides cancel each other in mono, 0: nothing in common, 1: mono
    Q_PROPERTY(double correlation READ correlation NOTIFY measured)
    Q_PROPERTY(double balance READ balance NOTIFY measured)     // -1 left, 1 right
    Q_PROPERTY(bool silent READ silent NOTIFY measured)
public:
    explicit StereoMeter(QQuickItem* parent = nullptr);
    void paint(QPainter* p) override;
    double correlation() const { return m_correlation; }
    double balance() const { return m_balance; }
    bool silent() const { return m_silent; }
signals:
    void measured();
private:
    void feed();
    void clear();
    static constexpr int SIDE = 260;
    std::vector<float> m_light = std::vector<float>(size_t(SIDE * SIDE), 0.f);
    double m_ll = 0, m_rr = 0, m_lr = 0;
    float m_peak = 0.1f;
    double m_correlation = 0, m_balance = 0;
    bool m_silent = true;
};

} // namespace halfstar
